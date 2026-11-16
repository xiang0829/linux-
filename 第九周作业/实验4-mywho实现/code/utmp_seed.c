#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>
#include <utmp.h>

/* 测试辅助：向 utmp 写入几条记录，供 who / mywho 读取比对。
 * WSL 没有登录管理器（login/sshd 都不写 utmp），所以这里用 pututline()
 * 直接构造记录；在真实 Linux 上这一步由 login、sshd 完成。 */
static void put(const char *line, const char *host, int secs_ago, pid_t pid)
{
    struct utmp e;

    memset(&e, 0, sizeof e);
    e.ut_type = USER_PROCESS;
    e.ut_pid  = pid;
    strncpy(e.ut_line, line, sizeof e.ut_line - 1);
    strncpy(e.ut_user, "yaoxiang", sizeof e.ut_user - 1);
    e.ut_tv.tv_sec = time(NULL) - secs_ago;
    if (host)
        strncpy(e.ut_host, host, sizeof e.ut_host - 1);

    setutent();
    if (pututline(&e) == NULL) {
        perror("pututline");
        exit(1);
    }
    endutent();
}

int main(void)
{
    put("tty1",  ":0",              3 * 3600, 1010);
    put("pts/0", "172.17.227.241", 42 * 60,   1234);
    put("pts/1", "172.17.227.241",  5 * 60,   1567);
    put("tty2",  NULL,             90 * 60,   1099);   /* 无登录主机的本地终端 */
    printf("已写入 4 条 utmp 记录\n");
    return 0;
}
