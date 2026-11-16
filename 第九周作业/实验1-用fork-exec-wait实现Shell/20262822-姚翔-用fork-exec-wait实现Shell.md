# 用 fork/exec/wait 实现带管道与重定向的 Shell

| 项目 | 内容 |
| --- | --- |
| 姓名 | 姚翔 |
| 学号 | 20262822 |
| 实验题目 | 利用 fork、exec、wait 编写一个具有执行命令功能的 Shell |
| 运行环境 | Ubuntu 26.04 LTS（WSL2，内核 6.18.33.2-microsoft-standard-WSL2+） |
| 编译工具 | gcc (Ubuntu 15.2.0-16ubuntu1)，`-Wall -Wextra` 下无警告 |
| 实验日期 | 2026 年 11 月 16 日 |

## 一、实验源码

全部功能集中在单个源文件 `myshell.c` 中，共 394 行。完整代码如下，后文对实现的说明均以此文件为准。

```c
/*
 * myshell.c —— 基于 fork / exec / wait 的简易 Shell
 *
 * 功能：
 *   1. 外部命令：fork 出子进程，子进程 execvp 搜索 PATH 后执行
 *   2. 内建命令：cd、exit（必须在父进程里执行，不能 fork）
 *   3. 管道：cmd1 | cmd2 | ... （最多 MAXPIPE 段）
 *   4. 重定向：> 覆盖写、>> 追加写、< 读入
 *   5. Ctrl-C：父 Shell 忽略 SIGINT，子进程恢复默认，信号只中断前台作业
 *   6. 退出状态：WIFEXITED / WEXITSTATUS 解析，被信号杀死时报告信号编号
 *
 * 编译：gcc -Wall -Wextra -O2 -o myshell myshell.c
 */

#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/wait.h>
#include <sys/types.h>

#define MAXLINE   1024          /* 一行命令的最大长度 */
#define MAXARGS   64            /* 单条命令的最大参数个数 */
#define MAXPIPE   16            /* 一条流水线最多的命令段数 */
#define MAXTOK    512           /* 词法单元总数上限 */
#define TOKBUFSZ  4096          /* 词法单元字符池大小 */

/* 一条简单命令：参数表 + 它自己的重定向目标 */
typedef struct {
    char *argv[MAXARGS];        /* 以 NULL 结尾，可直接交给 execvp */
    int   argc;
    char *infile;               /* < 后面的文件名，NULL 表示无 */
    char *outfile;              /* > 或 >> 后面的文件名 */
    int   append;               /* 1 表示 >> 追加，0 表示 > 截断 */
} Command;

static char    g_tokbuf[TOKBUFSZ];   /* 词法单元的字符池，避免就地切割破坏操作符 */
static char   *g_tok[MAXTOK];        /* 词法单元序列 */
static Command g_cmd[MAXPIPE];       /* 流水线中的各条命令 */

/* ------------------------------------------------------------------ */
/* 词法分析                                                            */
/* ------------------------------------------------------------------ */

static int is_blank(int c)
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

/*
 * 把一行输入切成单词与操作符（| < > >>）。
 * 采用"复制到字符池"而不是 strtok 就地切割：因为 "a|b" 这类紧贴写法
 * 需要在同一个字节上既结束单词、又保留操作符，就地写 '\0' 会互相破坏。
 * 返回词法单元个数。
 */
static int tokenize(char *line, char **tok, int maxtok)
{
    static char op_pipe[] = "|";
    static char op_in[]   = "<";
    static char op_out[]  = ">";
    static char op_app[]  = ">>";

    int    n    = 0;
    size_t used = 0;
    char  *p    = line;

    while (*p) {
        while (*p && is_blank((unsigned char)*p))
            p++;
        if (!*p)
            break;
        if (n >= maxtok - 1)
            break;                      /* 词法单元过多，多余部分忽略 */

        /* 操作符：即使与单词紧贴也能识别 */
        if (*p == '|' || *p == '<' || *p == '>') {
            if (*p == '|') {
                tok[n++] = op_pipe;
                p++;
            } else if (*p == '<') {
                tok[n++] = op_in;
                p++;
            } else if (p[1] == '>') {
                tok[n++] = op_app;
                p += 2;
            } else {
                tok[n++] = op_out;
                p++;
            }
            continue;
        }

        /* 普通单词：到空白或操作符为止 */
        char  *start = p;
        size_t len;
        while (*p && !is_blank((unsigned char)*p) &&
               *p != '|' && *p != '<' && *p != '>')
            p++;

        len = (size_t)(p - start);
        if (used + len + 1 > sizeof g_tokbuf)
            break;
        memcpy(g_tokbuf + used, start, len);
        g_tokbuf[used + len] = '\0';
        tok[n++] = g_tokbuf + used;
        used += len + 1;
    }
    return n;
}

/* ------------------------------------------------------------------ */
/* 语法分析：按 | 切开，并取出每条命令的重定向目标                      */
/* ------------------------------------------------------------------ */

/* 成功返回 NULL，失败返回错误说明（静态字符串） */
static const char *parse_pipeline(char **tok, int ntok,
                                  Command *cmds, int maxcmd, int *ncmd_out)
{
    int      n = 0;
    Command *c = &cmds[0];

    memset(c, 0, sizeof *c);

    for (int i = 0; i < ntok; i++) {
        char *t = tok[i];

        if (strcmp(t, "|") == 0) {
            if (c->argc == 0)
                return "语法错误：'|' 左边没有命令";
            if (n + 1 >= maxcmd)
                return "管道段数过多";
            c->argv[c->argc] = NULL;
            c = &cmds[++n];
            memset(c, 0, sizeof *c);
        } else if (strcmp(t, ">") == 0 || strcmp(t, ">>") == 0) {
            if (i + 1 >= ntok)
                return "语法错误：重定向缺少文件名";
            if (c->outfile)
                return "语法错误：输出重定向重复";
            c->outfile = tok[++i];
            c->append  = (t[1] == '>');
        } else if (strcmp(t, "<") == 0) {
            if (i + 1 >= ntok)
                return "语法错误：输入重定向缺少文件名";
            if (c->infile)
                return "语法错误：输入重定向重复";
            c->infile = tok[++i];
        } else {
            if (c->argc >= MAXARGS - 1)
                return "参数过多";
            c->argv[c->argc++] = t;
        }
    }

    if (c->argc == 0)
        return "语法错误：'|' 右边没有命令";

    c->argv[c->argc] = NULL;
    *ncmd_out = n + 1;
    return NULL;
}

/* ------------------------------------------------------------------ */
/* 内建命令                                                            */
/* ------------------------------------------------------------------ */

static int is_builtin(const char *name)
{
    return strcmp(name, "cd") == 0 || strcmp(name, "exit") == 0;
}

/*
 * 内建命令必须在 Shell 自己的进程里执行：cd 改的是"当前进程"的 cwd，
 * 若放进子进程，chdir 只会改子进程，Shell 自己的工作目录不变。
 */
static void run_builtin(Command *c, int *should_exit, int *exit_code)
{
    if (strcmp(c->argv[0], "exit") == 0) {
        *should_exit = 1;
        *exit_code   = (c->argc > 1) ? atoi(c->argv[1]) : 0;
        return;
    }

    /* cd [dir]，缺省回 HOME */
    const char *dir = (c->argc > 1) ? c->argv[1] : getenv("HOME");
    if (!dir)
        dir = "/";
    if (chdir(dir) != 0)
        fprintf(stderr, "cd: %s: %s\n", dir, strerror(errno));
}

/* ------------------------------------------------------------------ */
/* 等待与状态解析                                                      */
/* ------------------------------------------------------------------ */

/* waitpid 被信号打断（EINTR）时重试，直到真正等到子进程或真出错 */
static pid_t wait_for(pid_t pid, int *status)
{
    pid_t r;
    while ((r = waitpid(pid, status, 0)) == -1 && errno == EINTR)
        ;
    return r;
}

/*
 * bash 用 $? 表达上一条命令的结果，这里直接打印出来便于观察。
 * 退出码 0 视为成功，不打印。
 */
static void report_status(int status)
{
    if (WIFEXITED(status)) {
        int code = WEXITSTATUS(status);
        if (code != 0)
            printf("[exit %d]\n", code);
    } else if (WIFSIGNALED(status)) {
        printf("[killed by signal %d]\n", WTERMSIG(status));
    }
}

/* ------------------------------------------------------------------ */
/* 重定向：在子进程里做，dup2 之后标准输入/输出就指向文件了             */
/* ------------------------------------------------------------------ */

static int apply_redir(const Command *c)
{
    if (c->infile) {
        int fd = open(c->infile, O_RDONLY);
        if (fd < 0) {
            fprintf(stderr, "mysh: %s: %s\n", c->infile, strerror(errno));
            return -1;
        }
        if (dup2(fd, STDIN_FILENO) < 0) {
            close(fd);
            return -1;
        }
        close(fd);                 /* 原始 fd 已复制到 0，关掉避免泄漏 */
    }

    if (c->outfile) {
        int flags = O_WRONLY | O_CREAT | (c->append ? O_APPEND : O_TRUNC);
        int fd    = open(c->outfile, flags, 0644);
        if (fd < 0) {
            fprintf(stderr, "mysh: %s: %s\n", c->outfile, strerror(errno));
            return -1;
        }
        if (dup2(fd, STDOUT_FILENO) < 0) {
            close(fd);
            return -1;
        }
        close(fd);
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* 执行流水线                                                          */
/* ------------------------------------------------------------------ */

/*
 * 返回最后一条命令的 wait 状态。
 * 关键点：管道是"内核里的缓冲区"，写端关闭后读端才读到 EOF，
 * 所以父进程必须及时关掉自己手里不用的那一端，否则子进程永远等不到 EOF。
 */
static int run_pipeline(Command *cmds, int n)
{
    pid_t pids[MAXPIPE];
    int   prev = -1;                 /* 上一段管道留给本段的读端 */
    int   status = 0;

    for (int i = 0; i < n; i++) {
        int fd[2] = { -1, -1 };

        if (i < n - 1 && pipe(fd) < 0) {
            perror("pipe");
            if (prev >= 0)
                close(prev);
            return 1;
        }

        pid_t pid = fork();
        if (pid < 0) {
            perror("fork");
            if (prev >= 0)
                close(prev);
            if (fd[0] >= 0) { close(fd[0]); close(fd[1]); }
            return 1;
        }

        if (pid == 0) {
            /* 子进程：恢复被 Shell 忽略的信号，让 Ctrl-C 能正常终止它 */
            signal(SIGINT, SIG_DFL);
            signal(SIGQUIT, SIG_DFL);

            /* 接上上一段的读端 */
            if (prev >= 0) {
                if (dup2(prev, STDIN_FILENO) < 0)
                    _exit(1);
                close(prev);
            }
            /* 接上本段发给下一段的写端 */
            if (i < n - 1) {
                close(fd[0]);
                if (dup2(fd[1], STDOUT_FILENO) < 0)
                    _exit(1);
                close(fd[1]);
            }
            if (apply_redir(&cmds[i]) < 0)
                _exit(1);

            execvp(cmds[i].argv[0], cmds[i].argv);
            perror("exec");        /* 只有 exec 失败才会到这里 */
            _exit(127);
        }

        /* 父进程：只保留管道读端，其余立刻关掉 */
        pids[i] = pid;
        if (prev >= 0)
            close(prev);           /* 每一段的读端都在下一轮被关掉 */
        if (i < n - 1) {
            close(fd[1]);
            prev = fd[0];
        } else {
            prev = -1;
        }
    }

    for (int i = 0; i < n; i++) {
        if (wait_for(pids[i], &status) == -1) {
            perror("waitpid");
            return 1;
        }
    }
    return status;                    /* 最后一条命令的状态 */
}

/* ------------------------------------------------------------------ */
/* 主循环                                                              */
/* ------------------------------------------------------------------ */

int main(void)
{
    char line[MAXLINE];
    int  should_exit = 0;
    int  exit_code   = 0;

    /*
     * Shell 忽略 Ctrl-C：否则 sleep 3 时按 Ctrl-C，SIGINT 会同时送达
     * Shell 与子进程，Shell 自己被杀死。子进程在 fork 之后改回 SIG_DFL。
     */
    signal(SIGINT, SIG_IGN);
    signal(SIGQUIT, SIG_IGN);

    for (;;) {
        printf("mysh$ ");
        fflush(stdout);                /* 重定向到文件时行缓冲失效，必须手动刷新 */

        if (fgets(line, sizeof line, stdin) == NULL) {   /* Ctrl-D */
            putchar('\n');
            break;
        }

        int ntok = tokenize(line, g_tok, MAXTOK);
        if (ntok == 0)
            continue;                  /* 空行 */

        int ncmd = 0;
        const char *err = parse_pipeline(g_tok, ntok, g_cmd, MAXPIPE, &ncmd);
        if (err) {
            fprintf(stderr, "mysh: %s\n", err);
            continue;
        }

        /* 内建命令：只有单条且无重定向时才在父进程内直接执行 */
        if (ncmd == 1 && is_builtin(g_cmd[0].argv[0])) {
            if (g_cmd[0].infile || g_cmd[0].outfile) {
                fprintf(stderr, "mysh: %s: 内建命令不支持重定向\n",
                        g_cmd[0].argv[0]);
            }
            run_builtin(&g_cmd[0], &should_exit, &exit_code);
            if (should_exit)
                break;
            continue;
        }

        report_status(run_pipeline(g_cmd, ncmd));
    }

    return exit_code;
}
```

## 二、任务要求与完成情况

本次实验在"能执行命令"的基础版本之上，又增加了两项要求。三项任务分别对应代码中的不同位置，验证记录见第五章。

| 序号 | 任务要求 | 实现位置 | 验证记录 |
| --- | --- | --- | --- |
| 基础 | `fork` 建子进程、`execvp` 换映像、`waitpid` 回收，构成命令执行三段式 | `run_pipeline()`，第 269 行 | 图 1、图 2 |
| 基础 | `cd`、`exit` 作为内建命令在 Shell 自身进程中执行 | `run_builtin()`，第 181 行 | 5.1 节 |
| 基础 | `waitpid` 被信号打断时按 `EINTR` 重试 | `wait_for()`，第 202 行 | 5.2 节 |
| 基础 | 用 `WIFEXITED` / `WEXITSTATUS` / `WIFSIGNALED` 解析并报告退出状态 | `report_status()`，第 214 行 | 图 1、5.4 节 |
| 任务 1 | 父 Shell 忽略 `SIGINT`，子进程恢复默认处置，Ctrl-C 只中断前台作业 | 第 355 行、第 296 行 | 5.4 节 |
| 任务 2 | 支持管道，可串联多段命令 | `parse_pipeline()` 第 121 行、`run_pipeline()` 第 269 行 | 5.3 节 |
| 任务 2 | 支持 `>`、`>>`、`<` 三种重定向 | `apply_redir()`，第 229 行 | 5.3 节 |

## 三、实验原理

### 3.1 fork：一次调用，两次返回

`fork()` 为新进程复制父进程的 `task_struct`、地址空间（页表按写时复制处理）、文件描述符表和信号处置表。它最特殊的地方是"一次调用、两次返回"：在父进程中返回子进程的 PID，在子进程中返回 0，失败时返回 -1。因此 Shell 必须靠返回值分流：

```c
pid_t pid = fork();
if (pid == 0) {
    /* 这里是子进程：一切修改只发生在自己的地址空间里 */
} else if (pid > 0) {
    /* 这里是父进程：拿到子进程 PID，准备 wait */
}
```

由此可以推出一个关键结论：**子进程对自身状态的修改，父进程永远看不到**。`chdir` 改变的是进程的当前工作目录，而子进程的目录只是父进程的一份副本；`exit` 结束的也只是子进程。这正是 `cd`、`exit` 不能放进子进程执行的原因。

### 3.2 execvp：换掉进程的内容，而不是新建进程

`exec` 系列并不创建新进程，而是把当前进程的用户态映像整体替换成新程序的 ELF：代码段、数据段、堆、栈全部重建，但 **PID 不变，已打开的文件描述符默认保留**（除非该 fd 带 `FD_CLOEXEC` 标志）。`execvp` 的两个字母分别表示：

- `p`：按环境变量 `PATH` 逐目录搜索可执行文件，不需要写绝对路径；
- `v`：参数以字符串指针数组传入，数组必须以 `NULL` 结尾。

正因为映像被替换，`execvp` 成功时"不返回"；只有失败才返回 -1 并设置 `errno`。所以子进程里 `execvp` 之后的那行代码必须用 `_exit(127)` 结束进程，而不能 `return`：一旦返回到主循环，就会出现父子两个 Shell 抢同一个终端。

### 3.3 waitpid 与退出状态

父进程必须回收子进程，否则子进程结束后会留在僵尸状态（`Z`），占用进程表项。`waitpid(pid, &status, 0)` 中的 `status` 不是退出码，而是一组位编码：

- 低 7 位（bit 0～6）：终止该进程的信号编号；
- bit 7：是否产生 core dump；
- 高 8 位（bit 8～15）：正常退出时的退出码。

标准库提供了 `WIFEXITED`、`WEXITSTATUS`、`WIFSIGNALED`、`WTERMSIG` 等宏来解码，直接读 `status` 会得到错误结论。

`waitpid` 还有一个容易被忽略的细节：若父进程在阻塞等待期间收到信号，且该信号设有处理函数（未设 `SA_RESTART`），系统调用会提前返回 -1 并置 `errno` 为 `EINTR`，此时子进程并没有结束。因此必须写成循环重试，而不是把 `-1` 一律当成错误：

```c
while ((r = waitpid(pid, status, 0)) == -1 && errno == EINTR)
    ;
```

### 3.4 管道的内核实现

`pipe(fds)` 创建一对文件描述符：`fds[0]` 只读，`fds[1]` 只写，两者指向内核中的同一块环形缓冲区（默认容量 64 KiB）。管道有三条必须记住的语义：

1. 写端写入的数据由读端按序读出，先进先出；
2. **所有写端 fd 都关闭后**，读端的 `read` 才返回 0（EOF）；
3. 只要还有任何一个写端开着，读端在缓冲区为空时就会阻塞等待。

第 2、3 条决定了管道的实现难点：父进程在 `fork` 出子进程后，必须立刻关闭自己手里不用的那一端。否则即使子进程写完退出，父进程仍持有写端，读端就永远等不到 EOF，`ls | head` 这类命令会一直挂着不返回。

### 3.5 dup2 与文件描述符表

`dup2(oldfd, newfd)` 的行为是：若 `newfd` 已打开则先关闭它，然后让 `newfd` 指向 `oldfd` 所指向的那个"打开文件描述"。此后对 `newfd` 的读写就等于对 `oldfd` 的读写，两者共享文件偏移。

文件描述符表是"每进程一份"的，而"打开文件描述"是系统级的。`fork` 之后父子进程各有一张 fd 表，但表项指向同一个打开文件描述，因此共享文件偏移。这也解释了为什么重定向要在**子进程里**做：`dup2(fd, STDOUT_FILENO)` 只改子进程的 fd 1，父 Shell 的标准输出不受影响，下一条命令仍然输出到终端。

### 3.6 信号、进程组与 Ctrl-C

在终端里按下 Ctrl-C，并不是程序自己"检测到"了这个按键，而是终端行规程把 `^C`（0x03）翻译成 `SIGINT`，发送给**前台进程组**中的所有进程。

基础版本的 Shell 没有改变进程组，`fork` 出来的子进程与 Shell 同属一个前台进程组，所以 `sleep 3` 运行时按 Ctrl-C，Shell 和 `sleep` 会同时收到 `SIGINT`，两者都按默认处置终止——Shell 就这样"陪葬"了。

本实验采用的解决办法是让两者的处置不同：父 Shell 用 `signal(SIGINT, SIG_IGN)` 忽略，子进程在 `fork` 之后、`exec` 之前用 `signal(SIGINT, SIG_DFL)` 恢复默认。这里有一个必须注意的规则：**被设置为"忽略"的信号在 `exec` 之后仍然保持忽略**，只有"有处理函数"的信号才会在 `exec` 后被重置为默认。因此子进程若不在 `exec` 前显式恢复，`sleep` 同样会免疫 Ctrl-C，Ctrl-C 就彻底失效了。

## 四、实现过程

### 4.1 词法分析：`tokenize()`（第 61 行）

输入的一行要同时切出"单词"和"操作符"两类词法单元。最初的版本直接用 `strtok` 按空白切分，加上管道后立刻遇到问题：`echo hi|tr a-z A-Z` 这种紧贴写法里，`hi` 与 `|` 之间没有空白，`strtok` 会把 `hi|tr` 当成一个单词；而如果为了切开它就在 `|` 的位置写 `'\0'`，操作符本身又被破坏，无法再识别。

最终改为"扫描 + 复制"：字符指针只负责定位，切出的每个单元复制到静态字符池 `g_tokbuf` 中再补 `'\0'`，原缓冲区不被修改。这样同一个字节既可以结束前一个单词，又可以作为下一个操作符被识别，`a|b` 与 `a | b` 的结果完全一致。`>>` 单独处理，避免被当成两个 `>`。

### 4.2 语法分析：`parse_pipeline()`（第 121 行）

按 `|` 把词法单元序列切成若干段，每段填入一个 `Command` 结构：

```c
typedef struct {
    char *argv[MAXARGS];   /* 以 NULL 结尾，可直接交给 execvp */
    int   argc;
    char *infile;          /* < 的文件名 */
    char *outfile;         /* > 或 >> 的文件名 */
    int   append;          /* 1 表示追加 */
} Command;
```

重定向的目标文件在扫描过程中被取出并从参数表中移除，因此 `execvp` 看到的参数里不会残留 `>` 和文件名——否则 `ls > out.txt` 会把 `>` 当成 `ls` 的参数。函数同时做语法检查：`|` 两侧为空、重定向缺少文件名、重复重定向都会返回错误说明，由主循环打印后继续读下一行，而不是让 Shell 退出。

### 4.3 内建命令：`run_builtin()`（第 181 行）

只有 `cd` 和 `exit` 两个。判断条件是"单条命令且是内建命令"，命中后直接在父进程执行：`cd` 调 `chdir`，失败时用 `strerror(errno)` 说明原因；`exit` 置退出标志，并支持 `exit 3` 这样的退出码参数。

内建命令带重定向（如 `cd /tmp > log`）时，本实现打印一条提示后仍执行命令本身，不改变 fd。这是有意保留的边界，原因见 7.1 节。

### 4.4 重定向：`apply_redir()`（第 229 行）

在子进程中、`execvp` 之前完成：

```c
int flags = O_WRONLY | O_CREAT | (c->append ? O_APPEND : O_TRUNC);
int fd = open(c->outfile, flags, 0644);
dup2(fd, STDOUT_FILENO);
close(fd);
```

`>` 与 `>>` 的差别只在 `O_TRUNC` 与 `O_APPEND`：前者把文件截断为 0 再写，后者定位到末尾追加。`dup2` 之后原始 `fd` 必须关闭，否则每执行一条重定向命令就泄漏一个描述符；而 `dup2` 复制出的 fd 1 会在 `exec` 后继续有效，程序照常往"标准输出"写就会写进文件。

### 4.5 管道执行：`run_pipeline()`（第 269 行）

对流水线中的第 `i` 段，循环做四件事：若不是最后一段就先 `pipe(fd)`；`fork`；子进程先接输入端、再接输出端，然后 `execvp`；父进程关掉自己不用的 fd，并记下 PID。

```c
/* 子进程：先接上一段的读端 */
if (prev >= 0) { dup2(prev, STDIN_FILENO); close(prev); }
/* 再接本段发给下一段的写端 */
if (i < n - 1) { close(fd[0]); dup2(fd[1], STDOUT_FILENO); close(fd[1]); }
if (apply_redir(&cmds[i]) < 0) _exit(1);
execvp(cmds[i].argv[0], cmds[i].argv);
```

父子两边的关闭动作是配对的，`echo hi | tr a-z A-Z` 执行时 fd 的归属变化如下：

| 时刻 | 父进程 | 子进程 A（echo） | 子进程 B（tr） |
| --- | --- | --- | --- |
| `pipe2([3,4])` 之后 | 3 读、4 写 | — | — |
| `fork` 出 A 之后 | 关闭 4，保留 3 | 关闭 3，`dup2(4,1)`，关闭 4 | — |
| `fork` 出 B 之后 | 关闭 3 | 写端只剩 fd 1 | `dup2(3,0)`，关闭 3 |
| `execvp` 之后 | 3、4 均已关闭 | echo 向 fd 1 写 | tr 从 fd 0 读 |

父进程把 3、4 全部关掉，是读端能读到 EOF 的前提；两个子进程各自只留下需要的方向，才不会互相拖住。

所有子进程 `fork` 完成后，父进程按创建顺序逐个 `wait_for`，只把最后一段的状态作为整条流水线的结果返回，这与 shell 的 `$?` 只反映最后一条命令的语义一致。

### 4.6 信号处理：让 Ctrl-C 只打前台作业

主函数开头设置忽略：

```c
signal(SIGINT, SIG_IGN);
signal(SIGQUIT, SIG_IGN);
```

子进程在 `fork` 之后第一件事就是恢复默认：

```c
signal(SIGINT, SIG_DFL);
signal(SIGQUIT, SIG_DFL);
```

这两行必须写在 `execvp` 之前，理由见 3.6 节。`SIGQUIT`（Ctrl-\）一并处理，因为它同样会终止整个前台进程组。

### 4.7 状态解析：`report_status()`（第 214 行）

正常退出且退出码非 0 时打印 `[exit N]`；被信号终止时打印 `[killed by signal N]`。退出码 0 不打印，以免屏幕被成功命令刷满。这一行标记是后续用 `strace` 核对 `exit_group` 参数时的直接对照物。

## 五、运行验证

编译与启动：

```bash
cd ~/os-lab
gcc -Wall -Wextra -O2 -o myshell myshell.c
./myshell
```

### 5.1 基础命令与内建命令

![图 1 基础版本的交互运行](screenshots/01-interactive-run.png)

*图 1　修正编译错误后的交互运行：`pwd` 显示当前目录，`ls -l /tmp` 正常列出内容，`echo hello world` 输出两个参数，`cd /tmp` 与不带参数的 `cd` 均无输出也无报错，`ls /notexist` 由子进程失败并打印 `[exit 2]`，命令名拼错的 `sleep3` 打印 `exec: No such file or directory` 与 `[exit 127]`，最后 `exit` 结束 Shell。*

图 1 开头还保留了一次真实的编译报错：`myshell.c:2:1: error: expected identifier or '(' before 'for'`，出错位置正是主循环的 `for (;;)` 那一行，改正后重新编译通过。把这段过程留在截图里，是为了说明编译期的语法错误与运行期的行为是两件事——前者编译器直接拒绝，后者只能靠实跑和 `strace` 观察。

内建命令是否真的改变了 Shell 自己的工作目录，用 `pwd` 可以直接看出来：

```text
mysh$ pwd
/home/yaoxiang/os-lab
mysh$ cd /tmp
mysh$ pwd
/tmp
mysh$ cd
mysh$ pwd
/home/yaoxiang
mysh$ exit
```

`cd` 前后 `pwd` 的输出确实变了，说明 `chdir` 作用在 Shell 自身进程上；如果把它放进子进程，`pwd` 会一直停在 `/home/yaoxiang/os-lab`。不带参数的 `cd` 回到 `HOME`，行为与 bash 一致。

`exit` 的退出码会原样传给父 shell。用 `strace -e trace=exit_group` 可以直接看到：

```text
$ strace -e trace=exit_group ./myshell < in.txt     # in.txt 内容为 exit 3
mysh$ exit_group(3)                           = ?
+++ exited with 3 +++
```

### 5.2 用 strace 观察进程视角

![图 2 strace 跟踪进程活动](screenshots/02-strace-process.png)

*图 2　`strace -f -e trace=process ./myshell`：`clone` 产生子进程（PID 1212）后，该子进程连续 4 次 `execve` 搜索 PATH（`/usr/local/sbin/ls`、`/usr/local/bin/ls`、`/usr/sbin/ls` 均返回 ENOENT，`/usr/bin/ls` 成功），父进程的 `wait4(1212 <unfinished ...>` 表明它确实阻塞在等待上，子进程 `exit_group(0)` 之后才 `resumed`；执行 `ls /notexist` 的子进程以退出码 2 结束，对应正文的 `[exit 2]`；执行 `cd /tmp` 前后没有任何 process 类系统调用。*

这张图里有四处值得单独说明。

**第一，`fork` 在 x86-64 上表现为 `clone`。** glibc 的 `fork()` 并不是独立的系统调用，而是用 `clone` 带 `SIGCHLD` 标志实现的，所以 `-e trace=process` 抓到的是 `clone(child_stack=NULL, flags=CLONE_CHILD_CLEARTID|CLONE_CHILD_SETTID|SIGCHLD, ...)`，返回值就是新进程的 PID。

**第二，一次 `execvp` 会留下多次 `execve`。** 图中同一 PID 连续出现 4 次 `execve`，前 3 次都是 `ENOENT`，第 4 次（`/usr/bin/ls`）返回 0。这不是程序写错了，而是 `execvp` 的 `p` 在起作用：它按 `PATH` 的目录顺序逐个尝试，直到找到为止。用 `execv` 写死路径就只会有一次 `execve`。

**第三，`wait4` 的 `<unfinished ...>` 是父进程阻塞的直接证据。** strace 在系统调用进入时先打印 `<unfinished ...>`，返回后补上 `resumed` 和结果；这一对标记之间的时间差，就是父进程真正被挂起的时间。resumed 行里 `[{WIFEXITED(s) && WEXITSTATUS(s) == 0}]` 正是 `waitpid` 填回 `status` 后，strace 用同一组宏解码出来的结果。

**第四，`cd /tmp` 在进程视角下"什么都没发生"。** 从输入 `cd /tmp` 到下一个提示符之间，没有任何 `clone`、`execve`、`wait4`。这正是内建命令的定义：它不创建进程，只是在 Shell 自己的 `fs_struct` 上改了工作目录。

### 5.3 管道与重定向

先把三条能力放在一次会话里跑通：

```text
mysh$ echo hello world
hello world
mysh$ echo hello world | tr a-z A-Z
HELLO WORLD
mysh$ ls /etc | head -3 | wc -l
3
mysh$ echo hello > /tmp/ms.txt
mysh$ echo world >> /tmp/ms.txt
mysh$ cat < /tmp/ms.txt
hello
world
mysh$ ls /notexist
ls: cannot access '/notexist': No such file or directory
[exit 2]
mysh$ exit 3
```

`HELLO WORLD` 说明两段管道的数据通路成立；`3` 说明三段管道 `ls | head | wc -l` 也能串起来，且中间段的输出确实喂给了下一段；`>` 建文件、`>>` 追加、`<` 读取三者连续使用后文件内容是两行，说明 `O_TRUNC` 与 `O_APPEND` 的差别被正确实现。

对应的系统调用序列（`strace -f -e trace=process,pipe2,dup2,close`，已略去动态链接与解交错产生的 `<unfinished>/<resumed>` 标记）：

```text
468   pipe2([3, 4], 0)                  = 0
468   clone(...)                        = 469
468   close(4)                          = 0
468   clone(...)                        = 470
469   close(3)                          = 0
468   close(3)                          = 0
469   dup2(4, 1)                        = 1
469   close(4)                          = 0
470   dup2(3, 0)                        = 0
470   close(3)                          = 0
468   wait4(469 <unfinished ...>
469   execve("/usr/bin/echo", ["echo", "hi"], ...) = 0
470   execve("/usr/bin/tr", ["tr", "a-z", "A-Z"], ...) = 0
468   <... wait4 resumed>, [{WIFEXITED(s) && WEXITSTATUS(s) == 0}], 0, NULL) = 469
468   wait4(470 <unfinished ...>
470   exit_group(0)                     = ?
468   <... wait4 resumed>, [{WIFEXITED(s) && WEXITSTATUS(s) == 0}], 0, NULL) = 470
```

这段记录与 4.5 节的 fd 表完全对应：父进程 468 在两次 `clone` 之间先关掉写端 4，再在下一次循环关掉读端 3；子进程 469 关 3、把 4 复制到 1；子进程 470 把 3 复制到 0、关 3。两个 `wait4` 都是先 `<unfinished ...>` 再 `resumed`，说明父进程确实是阻塞等待，而不是忙等或轮询。

### 5.4 Ctrl-C 只中断前台作业

修改前后的差别用同一个动作就能看出来。修改前：

```text
mysh$ sleep 3
^Cecho still alive
exit
```

按下 Ctrl-C 之后，`SIGINT` 同时送达 `sleep` 和 `myshell`，两者都按默认处置终止。后面两行只是终端行规程的回显——Shell 进程已经不在了，没有任何命令被执行，也没有再出现 `mysh$` 提示符。

修改后：

```text
mysh$ sleep 3
^C[killed by signal 2]
mysh$ echo still alive
still alive
mysh$ exit
```

`[killed by signal 2]` 是父进程 `waitpid` 拿到 `WIFSIGNALED(status)` 后打印的，说明被信号终止的只有子进程；紧接着的 `echo still alive` 正常执行，说明 Shell 本身没有受影响。信号编号 2 就是 `SIGINT`。

这两个片段是在伪终端里实测的：Ctrl-C 由终端行规程转换为 `SIGINT` 发给前台进程组，与在 Windows Terminal 里按键的效果一致。

## 六、遇到的问题与解决方法

| 现象 | 原因 | 解决方法 |
| --- | --- | --- |
| 运行 `sleep 3` 时按 Ctrl-C，Shell 一起退出 | Shell 与子进程同属一个前台进程组，`SIGINT` 同时送达两者，且都按默认处置 | 父进程 `signal(SIGINT, SIG_IGN)`，子进程在 `exec` 前 `signal(SIGINT, SIG_DFL)` |
| 子进程里 `execvp` 失败后出现两个提示符、终端输入错乱 | `execvp` 失败后 `return` 回到主循环，父子两个 Shell 同时读同一个终端 | 失败分支改用 `_exit(127)`，子进程立即终止 |
| `cd` 执行成功但 `pwd` 不变 | `chdir` 只改子进程的当前目录，父进程的 `fs_struct` 不受影响 | 把 `cd`、`exit` 作为内建命令，在 Shell 自身进程中执行 |
| 管道命令执行完不返回，一直挂着 | 父进程仍持有管道写端，读端等不到 EOF | 每段 `fork` 后立即关闭自己不用的那一端 |
| `strace` 里出现 `close(3) = -1 EBADF` | 最后一段的读端在循环内已关闭，循环结束后又关了一次 | 读端统一在循环内关闭，末轮把 `prev` 置 -1 |
| 管道符紧贴单词时无法解析 | `strtok` 就地写 `'\0'` 会破坏紧贴的操作符字符 | 改为扫描后复制到字符池，原缓冲区不改动 |
| 输出重定向到文件后，屏幕上看不到提示符 | stdout 重定向到文件时是全缓冲，提示符留在缓冲区里 | 打印提示符后调用 `fflush(stdout)` |
| 管道符单独成行时程序崩溃或行为异常 | 没有做语法检查，空命令被当成合法输入去 `execvp` | `parse_pipeline()` 检查两侧是否为空，报错后继续主循环 |

其中前四条是这个实验里最费时间的：它们都不产生编译错误，只能靠 `strace` 和实际行为对比才能定位。特别是管道挂起那条，最初怀疑是 `waitpid` 顺序写错，后来在 `strace` 里看到读端一直停在 `read` 上、写端仍被父进程持有，才确认问题出在 fd 没有及时关闭。

## 七、不足与改进方向

### 7.1 已知的功能边界

- **不解析引号与转义。** 引号会被当成普通字符留在参数里，连续的空格也会被当作分隔符压掉一个，因此 `echo "a  b"` 得到的是两个带引号的单词。要支持就得在词法层维护引号状态机，而不是简单地按空白切分。
- **内建命令不支持重定向。** `cd /tmp > log` 只打印一条提示。正确做法是在父进程中用 `dup` 备份 fd 0/1、`dup2` 重定向、执行完再恢复，代价是要处理恢复失败的情况。
- **不支持 `2>` 与 `&>`。** 目前只能重定向 fd 1，标准错误仍然输出到终端。扩展时可在 `Command` 里为每个 fd 各存一个目标文件，在子进程中按 fd 号分别 `dup2`。
- **没有作业控制。** 不支持 `&` 后台运行、`jobs`/`fg`/`bg`，也没有用 `setpgid` 与 `tcsetpgrp` 把前台终端交给子进程组。

### 7.2 忽略信号带来的副作用

`SIG_IGN` 的做法足够简单，但它让 Shell 失去了对 Ctrl-C 的感知：在提示符处按 Ctrl-C 不会有任何反应，而 bash 会丢弃当前输入行并重新打印提示符。要做到 bash 那样，需要在父进程里安装 `SIGINT` 处理函数（置一个标志位），在 `fgets` 返回 `NULL` 且 `errno == EINTR` 时清空行缓冲重新提示，而不是简单地忽略。这是本实现与真实 shell 的主要差距。

### 7.3 其他可以继续做的方向

- 支持 `&&`、`;` 等命令连接符，需要把语法分析从"一条流水线"扩展成"命令列表"；
- 支持通配符展开（`glob`）与命令历史（读 `~/.bash_history` 或用 `readline`）；
- `MAXPIPE` 目前限死 16 段，可改为按 `|` 的个数动态分配 `Command` 数组。

## 八、实验总结

这次实验真正写下来的代码不到 400 行，但把"进程"这个抽象拆开看了一遍。最直接的体会是：`fork`、`exec`、`wait` 三个系统调用各自只做一件事——复制、替换、回收——Shell 的全部复杂性都来自它们的组合方式。管道看起来是个新功能，本质上只是"在 `fork` 之前多建一个 `pipe`，在 `exec` 之前多两次 `dup2`"；重定向同理，只是把 fd 1 指向了文件而不是终端。理解了 fd 表与打开文件描述的区别之后，这两件事就不再神秘。

另一个收获是调试手段。这个实验里最难的两个 bug（Shell 被 Ctrl-C 杀死、管道挂起）都不会报错，只能观察行为；`strace -f -e trace=process` 把"进程做了什么"变成可读的记录，`<unfinished ...>` 与 `resumed` 的配对、`WIFEXITED` 的解码结果，都比读代码更直接。之后再遇到"程序不返回"这类问题，先看它阻塞在哪个系统调用上，比凭直觉改代码有效得多。

## 九、参考资料

1. W. Richard Stevens, *Advanced Programming in the UNIX Environment*, 3rd Edition. Addison-Wesley, 2013.（第 8 章进程控制、第 15 章进程间通信）
2. Linux man-pages：[fork(2)](https://man7.org/linux/man-pages/man2/fork.2.html)、[execve(2)](https://man7.org/linux/man-pages/man2/execve.2.html)、[wait(2)](https://man7.org/linux/man-pages/man2/wait.2.html)、[pipe(2)](https://man7.org/linux/man-pages/man2/pipe.2.html)、[dup2(2)](https://man7.org/linux/man-pages/man2/dup.2.html)、[signal(7)](https://man7.org/linux/man-pages/man7/signal.7.html)
3. 孟宁, 娄嘉鹏.《庖丁解牛 Linux 操作系统分析》. 人民邮电出版社.（进程创建与程序加载相关章节）
4. IEEE Std 1003.1-2017（POSIX.1），Process Environment、Signal Concepts 相关条目。
