#ifndef ARASHOS_TEST_SUPPORT_H
#define ARASHOS_TEST_SUPPORT_H

/*
 * Helpers for tests whose code reads stdin / writes stdout
 * (platform_read_line, banner, command output, shell_run).
 *
 * - capture_stdout_* : redirect fd 1 to a pipe, in-process.  Safe
 *   because platform_write() fflushes stdout on every call.
 * - run_shell_capture / run_read_line_once / run_read_line_twice :
 *   fork a child with scripted stdin on a pipe and captured stdout.
 *   Forking gives every scenario a fresh stdin FILE buffer, which
 *   dup2()-ing stdin in-process would not reliably reset.
 *
 * Include this header after defining _POSIX_C_SOURCE (each test .c
 * does so before any include).
 */

#include <stddef.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include "platform.h"
#include "test_framework.h"

/* ------------------------------------------------------------------ */
/* In-process stdout capture                                          */
/* ------------------------------------------------------------------ */

typedef struct {
    int saved_fd;
    int pipefd[2];
} StdoutCapture;

TF_UNUSED
static int capture_stdout_begin(StdoutCapture *cap)
{
    fflush(stdout);
    cap->saved_fd = dup(STDOUT_FILENO);
    if (cap->saved_fd < 0)
        return -1;
    if (pipe(cap->pipefd) != 0)
        return -1;
    if (dup2(cap->pipefd[1], STDOUT_FILENO) < 0)
        return -1;
    return 0;
}

/* Restore stdout and copy everything written meanwhile into `out`. */
TF_UNUSED
static int capture_stdout_end(StdoutCapture *cap, char *out, size_t out_cap)
{
    ssize_t total = 0;
    ssize_t n;

    fflush(stdout);
    if (dup2(cap->saved_fd, STDOUT_FILENO) < 0)
        return -1;
    close(cap->saved_fd);
    close(cap->pipefd[1]);

    while ((size_t)total + 1 < out_cap &&
           (n = read(cap->pipefd[0], out + total,
                     out_cap - 1 - (size_t)total)) > 0)
        total += n;
    close(cap->pipefd[0]);

    if (out_cap > 0)
        out[total] = '\0';
    return (int)total;
}

/* ------------------------------------------------------------------ */
/* Helpers shared by the fork-based runners                           */
/* ------------------------------------------------------------------ */

TF_UNUSED
static int write_all(int fd, const char *data, size_t length)
{
    size_t written = 0;

    while (written < length) {
        ssize_t n = write(fd, data + written, length - written);
        if (n <= 0)
            return -1;
        written += (size_t)n;
    }
    return 0;
}

TF_UNUSED
static ssize_t read_all(int fd, char *out, size_t out_cap)
{
    ssize_t total = 0;
    ssize_t n;

    while ((size_t)total + 1 < out_cap &&
           (n = read(fd, out + total, out_cap - 1 - (size_t)total)) > 0)
        total += n;
    if (out_cap > 0)
        out[total] = '\0';
    return total;
}

TF_UNUSED
static int read_exact(int fd, void *dest, size_t length)
{
    size_t got = 0;

    while (got < length) {
        ssize_t n = read(fd, (char *)dest + got, length - got);
        if (n <= 0)
            return -1;
        got += (size_t)n;
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* Fork-based shell_run capture                                       */
/* ------------------------------------------------------------------ */

/*
 * Run shell_run() in a child whose stdin yields `input` and whose
 * stdout is captured into `out`.  Returns bytes captured, or -1 on
 * error.  Test inputs/outputs are far below the pipe capacity, so
 * writing all input before reading output cannot deadlock.
 */
TF_UNUSED
static int run_shell_capture(const char *input, char *out, size_t out_cap)
{
    int inpipe[2];
    int outpipe[2];
    pid_t pid;
    ssize_t total;
    int status = 0;

    if (out_cap > 0)
        out[0] = '\0';
    fflush(stdout); /* do not let the child flush a duplicate buffer */

    if (pipe(inpipe) != 0 || pipe(outpipe) != 0)
        return -1;

    pid = fork();
    if (pid < 0)
        return -1;

    if (pid == 0) { /* child */
        /* shell_run is declared in shell.h, included by the caller. */
        extern void shell_run(void);

        close(inpipe[1]);
        close(outpipe[0]);
        dup2(inpipe[0], STDIN_FILENO);
        dup2(outpipe[1], STDOUT_FILENO);
        close(inpipe[0]);
        close(outpipe[1]);

        shell_run();
        fflush(stdout);
        _exit(0);
    }

    /* parent */
    close(inpipe[0]);
    close(outpipe[1]);
    (void)write_all(inpipe[1], input, strlen(input));
    close(inpipe[1]);

    total = read_all(outpipe[0], out, out_cap);
    close(outpipe[0]);

    if (waitpid(pid, &status, 0) < 0 || !WIFEXITED(status) ||
        WEXITSTATUS(status) != 0)
        return -1;
    return (int)total;
}

/* ------------------------------------------------------------------ */
/* Fork-based platform_read_line capture                              */
/* ------------------------------------------------------------------ */

typedef struct {
    PlatformStatus status;
    size_t length;
    char buffer[128];
} ReadResult;

/* Read exactly one line from scripted stdin, in a forked child. */
TF_UNUSED
static int run_read_line_once(const char *input, size_t capacity,
                              ReadResult *result)
{
    int inpipe[2];
    int respipe[2];
    pid_t pid;
    int status = 0;

    memset(result, 0, sizeof(*result));
    fflush(stdout);

    if (pipe(inpipe) != 0 || pipe(respipe) != 0)
        return -1;

    pid = fork();
    if (pid < 0)
        return -1;

    if (pid == 0) { /* child */
        ReadResult r;
        char buf[128];

        memset(&r, 0, sizeof(r));
        memset(buf, 0, sizeof(buf));
        r.length = 999; /* sentinel: catches a callee that never sets it */

        close(inpipe[1]);
        close(respipe[0]);
        dup2(inpipe[0], STDIN_FILENO);
        close(inpipe[0]);

        r.status = platform_read_line(buf, capacity, &r.length);
        /* Only the first capacity-1 (+ NUL) bytes can be meaningful. */
        memcpy(r.buffer, buf, sizeof(r.buffer) - 1);
        r.buffer[sizeof(r.buffer) - 1] = '\0';

        (void)write_all(respipe[1], (const char *)&r, sizeof(r));
        _exit(0);
    }

    close(inpipe[0]);
    close(respipe[1]);
    (void)write_all(inpipe[1], input, strlen(input));
    close(inpipe[1]);

    if (read_exact(respipe[0], result, sizeof(*result)) != 0)
        return -1;
    close(respipe[0]);

    if (waitpid(pid, &status, 0) < 0 || !WIFEXITED(status) ||
        WEXITSTATUS(status) != 0)
        return -1;
    return 0;
}

/*
 * Read two lines from the same scripted stdin, in a forked child.
 * Used to prove an over-long line is consumed up to its newline, so
 * the following read starts at the next line.
 */
TF_UNUSED
static int run_read_line_twice(const char *input, size_t capacity1,
                               size_t capacity2, ReadResult *first,
                               ReadResult *second)
{
    int inpipe[2];
    int respipe[2];
    pid_t pid;
    int status = 0;

    memset(first, 0, sizeof(*first));
    memset(second, 0, sizeof(*second));
    fflush(stdout);

    if (pipe(inpipe) != 0 || pipe(respipe) != 0)
        return -1;

    pid = fork();
    if (pid < 0)
        return -1;

    if (pid == 0) { /* child */
        ReadResult r1;
        ReadResult r2;
        char buf1[128];
        char buf2[128];

        memset(&r1, 0, sizeof(r1));
        memset(&r2, 0, sizeof(r2));
        memset(buf1, 0, sizeof(buf1));
        memset(buf2, 0, sizeof(buf2));

        close(inpipe[1]);
        close(respipe[0]);
        dup2(inpipe[0], STDIN_FILENO);
        close(inpipe[0]);

        r1.status = platform_read_line(buf1, capacity1, &r1.length);
        memcpy(r1.buffer, buf1, sizeof(r1.buffer) - 1);
        r2.status = platform_read_line(buf2, capacity2, &r2.length);
        memcpy(r2.buffer, buf2, sizeof(r2.buffer) - 1);

        (void)write_all(respipe[1], (const char *)&r1, sizeof(r1));
        (void)write_all(respipe[1], (const char *)&r2, sizeof(r2));
        _exit(0);
    }

    close(inpipe[0]);
    close(respipe[1]);
    (void)write_all(inpipe[1], input, strlen(input));
    close(inpipe[1]);

    if (read_exact(respipe[0], first, sizeof(*first)) != 0 ||
        read_exact(respipe[0], second, sizeof(*second)) != 0)
        return -1;
    close(respipe[0]);

    if (waitpid(pid, &status, 0) < 0 || !WIFEXITED(status) ||
        WEXITSTATUS(status) != 0)
        return -1;
    return 0;
}

#endif /* ARASHOS_TEST_SUPPORT_H */
