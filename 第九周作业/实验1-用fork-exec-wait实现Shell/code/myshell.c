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
