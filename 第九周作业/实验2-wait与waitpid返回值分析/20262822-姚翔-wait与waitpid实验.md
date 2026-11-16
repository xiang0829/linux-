# wait 与 waitpid 的使用及 status 返回值逐位分析

| 项目 | 内容 |
| --- | --- |
| 姓名 | 姚翔 |
| 学号 | 20262822 |
| 实验题目 | 用 man wait、man waitpid 学习 wait/waitpid，并写测试代码说明 status 每一位的含义 |
| 运行环境 | Ubuntu 26.04 LTS（WSL2，内核 6.18.33.2-microsoft-standard-WSL2+） |
| 编译工具 | gcc (Ubuntu 15.2.0-16ubuntu1)，`-Wall -Wextra` 下无警告 |
| 实验日期 | 2026 年 11 月 16 日 |

## 一、实验目的

1. 通过 `man 2 wait` 与 `man 2 waitpid` 弄清两个函数的参数、返回值和错误码；
2. 自己写一段测试程序，把 `wait` 填回的 `status` 拆到每一位上，用实测数据说明 bit[6:0]、bit[7]、bit[15:8] 各表示什么；
3. 用这组数据反过来验证 `WIFEXITED`、`WEXITSTATUS`、`WIFSIGNALED`、`WTERMSIG`、`WCOREDUMP` 这些宏到底在判断什么。

## 二、手册怎么说的

`wait` 与 `waitpid` 在同一个手册页里，`man 2 wait` 打开后直接搜 `RETURN VALUE` 定位到返回值一节：

![图 1 man 2 wait 的 RETURN VALUE 小节](screenshots/01-man-wait-return-value.png)

*图 1　`man 2 wait` 的 RETURN VALUE 与 ERRORS 两节：`wait()` 成功返回被回收子进程的 PID，失败返回 -1；`waitpid()` 在指定 `WNOHANG` 且子进程状态未改变时返回 0；失败时的错误码包括 `ECHILD`、`EINTR`、`EINVAL`。*

从手册可以整理出下面几条关键信息。

**函数原型与等价关系。** `wait(&status)` 等价于 `waitpid(-1, &status, 0)`，它等待任意一个子进程；`waitpid` 的第一个参数决定等谁：`pid > 0` 等指定子进程，`pid == -1` 等任意子进程，`pid == 0` 等同进程组的任意子进程，`pid < -1` 等指定进程组的任意子进程。第三个参数 `options` 可以带 `WNOHANG`（不阻塞，没有已终止子进程就立刻返回 0）、`WUNTRACED`（子进程被停止时也返回）、`WCONTINUED`（被 `SIGCONT` 恢复时也返回）。

**返回值有三种情况。** 成功时返回状态发生变化的那个子进程 PID；带 `WNOHANG` 且没有子进程状态变化时返回 0；出错返回 -1 并设置 `errno`，常见的是 `ECHILD`（没有可等待的子进程）和 `EINTR`（等待期间被信号打断）。

**status 不是退出码，而是位编码。** 手册只说"用 `W*` 宏去解释"，没有给出位布局。原因是内核在结束子进程时，把一个"怎么结束的"信息压进了一个 `int`：正常退出时把退出码左移 8 位，被信号杀死时把信号编号放在低 7 位，另外用第 7 位记录有没有转储内存。所以 `status` 必须按位读，不能当成整数用。下一节把它写成表。

## 三、status 的位布局

| 位 | 含义 | 取值说明 |
| --- | --- | --- |
| bit[6:0] | 终止该进程的信号编号 | 正常退出时为 0；被信号杀死时为 1～64 |
| bit[7] | core dump 标志 | 进程因信号终止并转储内存时为 1 |
| bit[15:8] | 退出码 | 正常退出时的 `exit(n)` 的 n，范围 0～255 |

由此可以直接推出几个常见值：

- `exit(3)` → `3 << 8` = `0x0300`，低 9 位全 0；
- `exit(255)` → `0xFF00`，高 8 位能表示的最大退出码；
- 被 `SIGTERM`（15）杀死 → `0x000F`，只有低 7 位非 0；
- 段错误 `SIGSEGV`（11）且产生 core → `11 | 0x80` = `0x008B`，低 7 位是 11，第 7 位是 1。

**停止状态是另一套编码。** 子进程被 `SIGSTOP` 停下时，`status` 并不是"退出码 + 信号"的格式：低字节固定为 `0x7f` 表示"已停止"，让它停下的信号被放进高字节。所以 `SIGSTOP`（19）的停止状态是 `0x137f`，用 `WIFSTOPPED` 判断、`WSTOPSIG` 取信号，而不能拿 `WEXITSTATUS` 去读——那样会读出 19 这个根本不存在的"退出码"。这一点很容易被忽略，测试程序专门留了一个用例。

## 四、测试程序

程序对每个用例 `fork` 一个子进程，让子进程分别以不同方式结束，父进程回收后同时打印原始 `status`、二进制位、三个字段的数值和宏解释，做到"原始位"与"宏"互相对照。

```c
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
```

## 五、运行结果与逐例分析

![图 2 wait_status 的运行结果](screenshots/02-wait-status.png)

*图 2　`./wait_status` 的六个用例：前两个正常退出，中间的分别被 `SIGTERM` 与 `SIGSEGV` 终止（后者 `WCOREDUMP=1`），第五个是 `SIGSTOP` 停止状态，最后一个演示已无子进程时 `wait` 返回 -1 并置 `ECHILD`。*

### 5.1 用例 1：`exit(3)` → `0x0300`

```
status = 0x0300  0000 0011 0000 0000
bit[6:0]=0   bit[7]=0  bit[15:8]=3
```

二进制里高字节是 `0000 0011` 即 3，低 9 位全 0。说明进程没有被任何信号终止（低 7 位为 0），也没有 core dump，退出码就是 3。`WIFEXITED=1`、`WEXITSTATUS=3` 与手工拆位的结果一致。

### 5.2 用例 2：`exit(255)` → `0xFF00`

高字节 `1111 1111`，低 9 位仍全 0。退出码只能是 0～255，因为高字节只有 8 位；如果写 `exit(256)`，实际传给内核的是 `256 & 0xFF = 0`，父进程会看到退出码 0。这也是 shell 里 `$?` 总是 0～255 的原因。

### 5.3 用例 3：被 `SIGTERM` 杀死 → `0x000F`

```
status = 0x000f  0000 0000 0000 1111
bit[6:0]=15  bit[7]=0  bit[15:8]=0
```

低 7 位是 15，正好是 `SIGTERM` 的编号；高字节是 0。此时 `WIFEXITED=0`、`WIFSIGNALED=1`、`WTERMSIG=15`。关键点是：**被信号杀死时高字节没有意义**，不能用 `WEXITSTATUS` 去读；宏 `WEXITSTATUS` 在这个状态下返回 0，如果程序不加判断就打印"退出码 0"，会得出完全错误的结论。

### 5.4 用例 4：段错误 → `0x008B`，第 7 位置位

```
status = 0x008b  0000 0000 1000 1011
bit[6:0]=11  bit[7]=1  bit[15:8]=0
```

`0x8B = 0x0B | 0x80`：低 7 位 11 是 `SIGSEGV`，第 7 位 1 表示内核为该进程做了 core dump。`WCOREDUMP(status)` 就是取这一位。

这一位取决于 `RLIMIT_CORE`：如果 `ulimit -c` 是 0，内核不会转储，第 7 位就是 0，`WCOREDUMP` 返回假。图 2 里先执行了 `ulimit -c unlimited` 正是为了让这一位显出来。这一点也说明 `status` 记录的是"内核实际做了什么"，而不只是"进程怎么死的"。

### 5.5 用例 5：`SIGSTOP` 停止 → `0x137F`

```
status = 0x137f  0001 0011 0111 1111
停止编码: bit[7:0]=0x7f 表示“已停止”，bit[15:8]=19 是让它停下的信号
```

低字节是 `0x7f`（127），高字节是 19（`SIGSTOP`）。如果按"退出码"的规则去读，会误以为退出码是 19——这正是需要在报告里单独说明的原因。要等到这个状态，`waitpid` 必须带 `WUNTRACED`，否则父进程会一直等到子进程真正退出。程序随后用 `kill(pid, SIGCONT)` 让子进程继续并正常退出，避免留下僵尸进程。

### 5.6 用例 6：没有子进程时 `wait` 返回 -1

```
wait 返回 -1，errno=10（No child processes）
```

所有子进程都被回收后，`wait` 没有可等的对象，内核返回 `-1` 并置 `errno = ECHILD`。这说明 `wait` 的返回值为 -1 并不总是"程序出错"，也可能是"当前确实没有子进程"，调用方应结合 `errno` 判断。

### 5.7 把六组数据放在一起看

| 用例 | status | bit[6:0] | bit[7] | bit[15:8] | 判定 |
| --- | --- | --- | --- | --- | --- |
| `exit(3)` | `0x0300` | 0 | 0 | 3 | 正常退出，码 3 |
| `exit(255)` | `0xff00` | 0 | 0 | 255 | 正常退出，码 255 |
| `SIGTERM` | `0x000f` | 15 | 0 | — | 被信号 15 杀死 |
| `SIGSEGV` | `0x008b` | 11 | 1 | — | 被信号 11 杀死并 core |
| `SIGSTOP` | `0x137f` | `0x7f` | — | 19 | 被信号 19 停止 |
| 无子进程 | -1 | — | — | — | `errno=ECHILD` |

## 六、小结

`wait`/`waitpid` 的返回值有两层：函数本身返回"哪个子进程状态变了"（或 0、-1），`status` 指针带回的是"它怎么变的"。后者是位编码而不是整数退出码，高 8 位放退出码、低 7 位放终止信号、第 7 位放 core 标志，停止状态还要换一套编码。只记宏的用法也能写出能跑的代码，但一旦遇到"被信号杀死却打印退出码 0"这类问题，就必须回到位布局才能解释清楚。

实验里最值得记的一点是 `WEXITSTATUS` 在被信号杀死的场景下毫无意义——它不是"返回 0"，而是"这一位段根本没有被填写"。判断顺序必须是先 `WIFEXITED` 再取退出码，先 `WIFSIGNALED` 再取信号，顺序颠倒就会得到看似合理实则错误的结果。
