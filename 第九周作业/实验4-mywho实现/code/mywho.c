/*
 * mywho.c —— 用系统调用读取 utmp，实现与 who 一致的用户登录信息列表
 *
 * 用到的接口（glibc 对 utmp 文件的封装，底层是 open/read/close）：
 *   setutent()  回到 utmp 文件开头
 *   getutent()  顺序读出下一条 struct utmp 记录
 *   endutent()  关闭 utmp 文件
 *
 * 输出格式与 /usr/bin/who 保持一致：
 *   NAME(8) 空格 LINE(12) 空格 时间 "YYYY-mm-dd HH:MM" 空格 (登录主机)
 *
 * 编译：gcc -Wall -Wextra -O2 -o mywho mywho.c
 */

#define _DEFAULT_SOURCE

#include <stdio.h>
#include <string.h>
#include <time.h>
#include <utmp.h>

/* utmp 里的字段不保证以 '\0' 结尾，取出来先补上终止符 */
static void field(char *dst, size_t dstsz, const char *src, size_t srcsz)
{
    size_t n = 0;

    while (n < srcsz && src[n] != '\0')
        n++;
    if (n >= dstsz)
        n = dstsz - 1;
    memcpy(dst, src, n);
    dst[n] = '\0';
}

int main(int argc, char **argv)
{
    struct utmp *u;
    int header = 0;

    if (argc > 1 && strcmp(argv[1], "-H") == 0)
        header = 1;

    if (header)
        printf("%-8s %-12s %-10s %s\n", "NAME", "LINE", "TIME", "COMMENT");

    setutent();
    while ((u = getutent()) != NULL) {
        char user[UT_NAMESIZE + 1];
        char line[UT_LINESIZE + 1];
        char host[UT_HOSTSIZE + 1];
        char tbuf[32];
        struct tm *tm;
        time_t t;

        if (u->ut_type != USER_PROCESS)   /* 只保留真正的用户登录记录 */
            continue;

        field(user, sizeof user, u->ut_user, sizeof u->ut_user);
        if (user[0] == '\0')              /* 空用户名不是有效登录 */
            continue;

        field(line, sizeof line, u->ut_line, sizeof u->ut_line);
        field(host, sizeof host, u->ut_host, sizeof u->ut_host);

        t  = (time_t)u->ut_tv.tv_sec;
        tm = localtime(&t);
        if (!tm || strftime(tbuf, sizeof tbuf, "%Y-%m-%d %H:%M", tm) == 0)
            strcpy(tbuf, "?");

        printf("%-8s %-12s %s", user, line, tbuf);
        if (host[0] != '\0')
            printf(" (%s)", host);
        putchar('\n');
    }
    endutent();

    return 0;
}
