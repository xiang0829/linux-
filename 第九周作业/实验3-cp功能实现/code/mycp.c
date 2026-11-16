/*
 * mycp.c —— 用系统调用实现 cp 的文件复制功能
 *
 * 功能：
 *   1. 复制普通文件的内容，目标文件不存在则创建，存在则截断重写
 *   2. 目标是一个已存在的目录时，复制到该目录下并沿用源文件名
 *   3. -p 保留权限位与时间戳（对应 cp -p）
 *   4. -v 打印复制过程（对应 cp -v）
 *
 * 用到的系统调用（可用 man -k 查到）：
 *   open, read, write, close, fstat/stat, fchmod, utimensat
 *
 * 编译：gcc -Wall -Wextra -O2 -o mycp mycp.c
 */

#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <libgen.h>
#include <sys/stat.h>
#include <sys/types.h>

#define BUFSZ 65536

static int opt_preserve;
static int opt_verbose;

static void fail(const char *msg, const char *path)
{
    fprintf(stderr, "mycp: %s: %s: %s\n", msg, path, strerror(errno));
    exit(1);
}

/* read/write 都可能被信号打断或只完成一部分，必须循环到长度满足为止 */
static ssize_t read_full(int fd, void *buf, size_t len)
{
    size_t done = 0;

    while (done < len) {
        ssize_t n = read(fd, (char *)buf + done, len - done);

        if (n == 0)
            break;                       /* 读到文件末尾 */
        if (n < 0) {
            if (errno == EINTR)
                continue;
            return -1;
        }
        done += (size_t)n;
    }
    return (ssize_t)done;
}

static int write_full(int fd, const void *buf, size_t len)
{
    size_t done = 0;

    while (done < len) {
        ssize_t n = write(fd, (const char *)buf + done, len - done);

        if (n < 0) {
            if (errno == EINTR)
                continue;
            return -1;
        }
        done += (size_t)n;
    }
    return 0;
}

int main(int argc, char **argv)
{
    const char *src;
    const char *dst;
    char        dstpath[4096];
    struct stat sst, dst_st;
    int         in, out;
    char       *buf;
    ssize_t     n;
    long long   total = 0;

    /* 解析选项 */
    int i = 1;
    while (i < argc && argv[i][0] == '-' && argv[i][1] != '\0') {
        if (strcmp(argv[i], "-p") == 0)
            opt_preserve = 1;
        else if (strcmp(argv[i], "-v") == 0)
            opt_verbose = 1;
        else {
            fprintf(stderr, "mycp: 未知选项 %s\n", argv[i]);
            return 1;
        }
        i++;
    }
    if (argc - i != 2) {
        fprintf(stderr, "用法: mycp [-p] [-v] 源文件 目标文件\n");
        return 1;
    }
    src = argv[i];
    dst = argv[i + 1];

    /* 源文件必须是普通文件 */
    if (stat(src, &sst) < 0)
        fail("无法访问", src);
    if (S_ISDIR(sst.st_mode)) {
        fprintf(stderr, "mycp: 跳过目录 '%s'\n", src);
        return 1;
    }

    /* 目标是目录时，拼成“目录/源文件名”；先去掉目录名末尾的 '/'，避免出现 // */
    int dst_exists = (stat(dst, &dst_st) == 0);

    snprintf(dstpath, sizeof dstpath, "%s", dst);
    if (dst_exists && S_ISDIR(dst_st.st_mode)) {
        char base[4096];
        char dir[4096];
        size_t len;

        snprintf(base, sizeof base, "%s", src);
        snprintf(dir, sizeof dir, "%s", dst);
        len = strlen(dir);
        while (len > 1 && dir[len - 1] == '/')
            dir[--len] = '\0';

        snprintf(dstpath, sizeof dstpath, "%s/%s", dir, basename(base));
        dst_exists = (stat(dstpath, &dst_st) == 0);
    }

    /* 源和目标是同一个文件时拒绝复制，否则会把自己截断成空文件 */
    if (dst_exists && dst_st.st_ino == sst.st_ino && dst_st.st_dev == sst.st_dev) {
        fprintf(stderr, "mycp: '%s' 与 '%s' 是同一个文件\n", src, dstpath);
        return 1;
    }

    in = open(src, O_RDONLY);
    if (in < 0)
        fail("无法打开", src);

    /* 创建目标文件：已存在则清空，权限沿用源文件（受 umask 影响） */
    out = open(dstpath, O_WRONLY | O_CREAT | O_TRUNC, sst.st_mode & 07777);
    if (out < 0)
        fail("无法创建", dstpath);

    buf = malloc(BUFSZ);
    if (!buf) {
        fprintf(stderr, "mycp: 内存不足\n");
        return 1;
    }

    while ((n = read_full(in, buf, BUFSZ)) > 0) {
        if (write_full(out, buf, (size_t)n) < 0)
            fail("写入失败", dstpath);
        total += n;
    }
    if (n < 0)
        fail("读取失败", src);

    /* -p：权限位与访问/修改时间一并对齐源文件 */
    if (opt_preserve) {
        struct timespec ts[2];

        if (fchmod(out, sst.st_mode & 07777) < 0)
            fail("无法设置权限", dstpath);
        ts[0] = sst.st_atim;
        ts[1] = sst.st_mtim;
        if (futimens(out, ts) < 0)
            fail("无法设置时间戳", dstpath);
    }

    if (close(out) < 0)
        fail("关闭失败", dstpath);
    close(in);
    free(buf);

    if (opt_verbose)
        printf("'%s' -> '%s'（%lld 字节）\n", src, dstpath, total);

    return 0;
}
