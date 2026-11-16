/*
 * wait_status.c —— wait / waitpid 返回值逐位验证
 *
 * status 是一个 16 位的状态字，内核按位拼装：
 *   bit[6:0]   终止该进程的 signal 编号；正常退出时为 0
 *   bit[7]     core dump 标志；进程因信号终止并转储内存时为 1
 *   bit[15:8]  正常退出时的退出码（0~255）
 *
 * 父进程用 WIFEXITED / WEXITSTATUS / WIFSIGNALED / WTERMSIG /
 * WCOREDUMP 这组宏解码，本程序同时打印原始位，二者互为印证。
 *
 * 编译：gcc -Wall -Wextra -O2 -o wait_status wait_status.c
 */

#define _DEFAULT_SOURCE

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <errno.h>
#include <sys/wait.h>
#include <sys/types.h>

/* 把 status 拆成 "0000 0011 0000 0000" 这样便于按位对照 */
static void to_bits(int status, char *out, size_t n)
{
    char bin[17];

    for (int i = 0; i < 16; i++)
        bin[i] = (status & (1 << (15 - i))) ? '1' : '0';
    bin[16] = '\0';
    snprintf(out, n, "%.4s %.4s %.4s %.4s", bin, bin + 4, bin + 8, bin + 12);
}

static void show(const char *title, pid_t pid, int status)
{
    char bits[24];

    to_bits(status, bits, sizeof bits);
    printf("[%s]\n", title);
    printf("    status = 0x%04x  %s\n", status, bits);

    /* 停止不是“退出”，内核换了一套编码：低字节为 0x7f 标记，高字节放停止信号 */
    if (WIFSTOPPED(status)) {
        printf("    停止编码: bit[7:0]=0x%02x 表示“已停止”，bit[15:8]=%d 是让它停下的信号\n",
               status & 0xff, WSTOPSIG(status));
        printf("    宏解释: WIFSTOPPED=%d WSTOPSIG=%d WIFEXITED=%d WIFSIGNALED=%d\n",
               WIFSTOPPED(status) ? 1 : 0, WSTOPSIG(status),
               WIFEXITED(status) ? 1 : 0, WIFSIGNALED(status) ? 1 : 0);
        (void)pid;
        return;
    }

    printf("    bit[6:0]=%-2d 终止信号   bit[7]=%d core 标志   bit[15:8]=%-3d 退出码\n",
           status & 0x7f, (status >> 7) & 1, (status >> 8) & 0xff);
    printf("    宏解释: WIFEXITED=%d WEXITSTATUS=%d WIFSIGNALED=%d "
           "WTERMSIG=%d WCOREDUMP=%d\n",
           WIFEXITED(status) ? 1 : 0,
           WIFEXITED(status) ? WEXITSTATUS(status) : 0,
           WIFSIGNALED(status) ? 1 : 0,
           WIFSIGNALED(status) ? WTERMSIG(status) : 0,
           WCOREDUMP(status) ? 1 : 0);
    (void)pid;
}

static pid_t spawn(void (*child)(void))
{
    pid_t pid = fork();

    if (pid < 0) {
        perror("fork");
        exit(1);
    }
    if (pid == 0) {          /* 子进程：执行各自的动作后结束 */
        child();
        _exit(0);            /* 正常情况下走不到这里 */
    }
    return pid;
}

static void child_exit3(void)   { _exit(3); }
static void child_exit255(void) { _exit(255); }
static void child_term(void)    { kill(getpid(), SIGTERM); pause(); }
static void child_segv(void)    { *(volatile int *)0 = 1; }
static void child_stop(void)    { raise(SIGSTOP); }

int main(void)
{
    int   status;
    pid_t pid;

    printf("status 位布局:  bit[6:0]=终止信号  bit[7]=core 标志  "
           "bit[15:8]=退出码\n");

    /* 1. 正常退出，退出码 3 */
    pid = spawn(child_exit3);
    waitpid(pid, &status, 0);
    show("1. 子进程 _exit(3)", pid, status);

    /* 2. 正常退出，退出码 255：高 8 位能表示的最大值 */
    pid = spawn(child_exit255);
    wait(&status);                       /* wait(&st) 等价于 waitpid(-1,&st,0) */
    show("2. 子进程 _exit(255)（用 wait 回收）", pid, status);

    /* 3. 被 SIGTERM 杀死：低 7 位为 15，无 core */
    pid = spawn(child_term);
    waitpid(pid, &status, 0);
    show("3. 子进程被 SIGTERM 杀死", pid, status);

    /* 4. 段错误：低 7 位为 11，且 bit[7] 置位 */
    pid = spawn(child_segv);
    waitpid(pid, &status, 0);
    show("4. 子进程段错误（产生 core dump）", pid, status);

    /* 5. 被子进程 SIGSTOP 停下：需要 WUNTRACED 才能等到 */
    pid = spawn(child_stop);
    if (waitpid(pid, &status, WUNTRACED) == -1)
        perror("waitpid");
    else
        show("5. 子进程被 SIGSTOP 停止（WUNTRACED）", pid, status);
    kill(pid, SIGCONT);                  /* 让它继续并退出，避免留僵尸 */
    waitpid(pid, &status, 0);

    /* 6. 没有子进程时 wait 的返回值：-1 并置 ECHILD */
    errno = 0;
    pid = wait(&status);
    printf("[6. 已无子进程时调用 wait]\n");
    printf("    wait 返回 %d，errno=%d（%s）\n", (int)pid, errno, strerror(errno));
    if (pid == -1 && errno == ECHILD)
        printf("    说明 wait 还有“没有可回收子进程”这一种失败返回\n");

    return 0;
}
