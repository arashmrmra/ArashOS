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
 * Include this header after defining _POSIX_C_SOURCE >= 200809L
 * (each test .c does so before any include).  All POSIX mechanisms
 * used here (poll, clock_gettime, kill) are confined to this test
 * header; production code never sees them.
 *
 * Timeout policy (fork-based runners only):
 *   - Default per-scenario timeout: 5 seconds, overridable with the
 *     ARASHOS_TEST_TIMEOUT environment variable (whole seconds;
 *     "0" disables the timeout, an invalid value falls back to the
 *     default).  run_shell_capture_timeout() takes an explicit
 *     millisecond timeout instead: >0 uses it, 0 uses the
 *     environment/default, <0 waits indefinitely.
 *   - On timeout the child is sent SIGTERM, given a short grace
 *     period, then SIGKILL, and is always reaped with waitpid():
 *     no zombies are left behind.  The runner returns -1 with
 *     errno == ETIMEDOUT, so a timeout is a test failure, never a
 *     silent success.  The same -1/errno convention is used for
 *     other failures (errno preserved from the failing call where
 *     possible, EINVAL for bad arguments, EIO for a child that
 *     exited abnormally).
 */

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "platform.h"
#include "test_framework.h"

/* ------------------------------------------------------------------ */
/* Timeout helpers (internal)                                         */
/* ------------------------------------------------------------------ */

#define TS_DEFAULT_TIMEOUT_MS 5000L
#define TS_KILL_GRACE_MS 200LL

/* Resolve ARASHOS_TEST_TIMEOUT (seconds) to milliseconds: -1 = none. */
TF_UNUSED
static long ts_env_timeout_ms(void)
{
    const char *text = getenv("ARASHOS_TEST_TIMEOUT");
    char *end = NULL;
    long seconds;

    if (text == NULL || *text == '\0')
        return TS_DEFAULT_TIMEOUT_MS;
    errno = 0;
    seconds = strtol(text, &end, 10);
    if (errno != 0 || end == text || *end != '\0' || seconds < 0)
        return TS_DEFAULT_TIMEOUT_MS;
    if (seconds == 0)
        return -1; /* explicitly disabled (debugging aid) */
    if (seconds > 2000000L)
        return TS_DEFAULT_TIMEOUT_MS; /* implausible; avoid overflow */
    return seconds * 1000L;
}

/* requested_ms: >0 explicit, 0 environment/default, <0 no timeout. */
TF_UNUSED
static long ts_resolve_timeout_ms(long requested_ms)
{
    if (requested_ms < 0)
        return -1;
    if (requested_ms > 0)
        return requested_ms;
    return ts_env_timeout_ms();
}

TF_UNUSED
static long long ts_now_ms(void)
{
    struct timespec ts;

    if (clock_gettime(CLOCK_MONOTONIC, &ts) == 0)
        return (long long)ts.tv_sec * 1000LL +
               (long long)(ts.tv_nsec / 1000000L);
    return (long long)time(NULL) * 1000LL;
}

TF_UNUSED
static long long ts_deadline_ms(long timeout_ms)
{
    if (timeout_ms < 0)
        return -1;
    return ts_now_ms() + (long long)timeout_ms;
}

/* Milliseconds until deadline for poll(), or -1 = wait forever. */
TF_UNUSED
static int ts_remaining_ms(long long deadline)
{
    long long remaining;

    if (deadline < 0)
        return -1;
    remaining = deadline - ts_now_ms();
    if (remaining <= 0)
        return 0;
    if (remaining > 2000000000LL)
        return 2000000000;
    return (int)remaining;
}

TF_UNUSED
static void ts_sleep_slice(void)
{
    struct timespec req;

    req.tv_sec = 0;
    req.tv_nsec = 5 * 1000 * 1000L; /* 5 ms */
    (void)nanosleep(&req, NULL);
}

/*
 * poll() one fd until it is ready or the deadline passes.
 * Returns 1 = ready (*revents_out set), 0 = timed out, -1 = error
 * (errno preserved).  A deadline of -1 waits indefinitely.
 */
TF_UNUSED
static int ts_poll_fd(int fd, short events, long long deadline,
                      short *revents_out)
{
    struct pollfd pfd;

    pfd.fd = fd;
    pfd.events = events;
    pfd.revents = 0;
    for (;;) {
        int result = poll(&pfd, 1, ts_remaining_ms(deadline));

        if (result > 0) {
            *revents_out = pfd.revents;
            return 1;
        }
        if (result == 0)
            return 0;
        if (errno == EINTR) {
            pfd.revents = 0;
            if (deadline >= 0 && ts_now_ms() >= deadline)
                return 0;
            continue;
        }
        return -1;
    }
}

TF_UNUSED
static int ts_set_nonblocking(int fd)
{
    int flags = fcntl(fd, F_GETFL, 0);

    if (flags < 0)
        return -1;
    return fcntl(fd, F_SETFL, flags | O_NONBLOCK);
}

/* ------------------------------------------------------------------ */
/* Child reaping (internal)                                           */
/* ------------------------------------------------------------------ */

/* 0 = reaped, 1 = still running at deadline, -1 = error. */
TF_UNUSED
static int ts_reap_bounded(pid_t pid, long long deadline, int *status_out)
{
    for (;;) {
        pid_t result = waitpid(pid, status_out, WNOHANG);

        if (result == pid)
            return 0;
        if (result < 0) {
            if (errno == EINTR)
                continue;
            return -1;
        }
        if (deadline >= 0 && ts_now_ms() >= deadline)
            return 1;
        ts_sleep_slice();
    }
}

/*
 * Terminate a still-running child (SIGTERM, brief grace, SIGKILL)
 * and reap it.  Returns 0 when the child has been reaped, -1 if
 * waitpid() itself fails (e.g. ECHILD: already reaped elsewhere).
 */
TF_UNUSED
static int ts_kill_and_reap(pid_t pid, int *status_out)
{
    int result;

    (void)kill(pid, SIGTERM);
    result = ts_reap_bounded(pid, ts_now_ms() + TS_KILL_GRACE_MS,
                             status_out);
    if (result == 0)
        return 0;
    if (result < 0)
        return -1;
    (void)kill(pid, SIGKILL);
    for (;;) {
        pid_t waited = waitpid(pid, status_out, 0);

        if (waited == pid)
            return 0;
        if (waited < 0 && errno == EINTR)
            continue;
        return -1;
    }
}

/* ------------------------------------------------------------------ */
/* Deadline-bounded pipe I/O (internal)                               */
/*                                                                    */
/* Return convention: 0 = success, 1 = deadline passed (errno set   */
/* to ETIMEDOUT by the caller-facing wrappers), -1 = I/O error.     */
/* The fd must be O_NONBLOCK (see ts_set_nonblocking).              */
/* ------------------------------------------------------------------ */

TF_UNUSED
static int ts_write_all_timed(int fd, const char *data, size_t length,
                              long long deadline)
{
    size_t written = 0;

    while (written < length) {
        short revents = 0;
        int ready = ts_poll_fd(fd, POLLOUT, deadline, &revents);
        ssize_t n;

        if (ready == 0) {
            errno = ETIMEDOUT;
            return 1;
        }
        if (ready < 0)
            return -1;
        if ((revents & (POLLERR | POLLHUP | POLLNVAL)) != 0 &&
            (revents & POLLOUT) == 0) {
            errno = EPIPE; /* reader is gone; write below would too */
            return -1;
        }
        n = write(fd, data + written, length - written);
        if (n > 0) {
            written += (size_t)n;
            continue;
        }
        if (n < 0 && errno == EINTR)
            continue;
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
            continue;
        if (n == 0)
            errno = EIO;
        return -1;
    }
    return 0;
}

/*
 * Read until EOF, storing at most out_cap-1 bytes (+ NUL by caller).
 * Excess output is drained and discarded so a verbose child cannot
 * block on a full pipe while we wait for it to exit.  *total_out is
 * set on every path to the number of bytes stored.
 */
TF_UNUSED
static int ts_read_all_timed(int fd, char *out, size_t out_cap,
                             long long deadline, ssize_t *total_out)
{
    ssize_t total = 0;

    *total_out = 0;
    for (;;) {
        char scratch[256];
        char *dest = scratch;
        size_t want = sizeof(scratch);
        short revents = 0;
        int ready;
        ssize_t n;

        if (out_cap > 0 && (size_t)total + 1 < out_cap) {
            dest = out + total;
            want = out_cap - 1 - (size_t)total;
        }
        ready = ts_poll_fd(fd, POLLIN, deadline, &revents);
        if (ready == 0) {
            errno = ETIMEDOUT;
            *total_out = total;
            return 1;
        }
        if (ready < 0) {
            *total_out = total;
            return -1;
        }
        if ((revents & POLLNVAL) != 0) {
            errno = EBADF;
            *total_out = total;
            return -1;
        }
        if ((revents & (POLLIN | POLLHUP | POLLERR)) == 0)
            continue;
        n = read(fd, dest, want);
        if (n > 0) {
            if (dest != scratch)
                total += n;
            continue;
        }
        if (n == 0)
            break; /* EOF: every write end is closed */
        if (errno == EINTR)
            continue;
        if (errno == EAGAIN || errno == EWOULDBLOCK)
            continue; /* spurious wakeup / HUP race */
        *total_out = total;
        return -1;
    }
    *total_out = total;
    return 0;
}

TF_UNUSED
static int ts_read_exact_timed(int fd, void *dest, size_t length,
                               long long deadline)
{
    size_t got = 0;

    while (got < length) {
        short revents = 0;
        int ready = ts_poll_fd(fd, POLLIN, deadline, &revents);
        ssize_t n;

        if (ready == 0) {
            errno = ETIMEDOUT;
            return 1;
        }
        if (ready < 0)
            return -1;
        if ((revents & POLLNVAL) != 0) {
            errno = EBADF;
            return -1;
        }
        if ((revents & (POLLIN | POLLHUP | POLLERR)) == 0)
            continue;
        n = read(fd, (char *)dest + got, length - got);
        if (n > 0) {
            got += (size_t)n;
            continue;
        }
        if (n == 0) {
            errno = EIO; /* EOF before the full record arrived */
            return -1;
        }
        if (errno == EINTR)
            continue;
        if (errno == EAGAIN || errno == EWOULDBLOCK)
            continue;
        return -1;
    }
    return 0;
}

/* In a forked child: reset SIGPIPE and close a pipe fd unless it is
   one of the standard descriptors dup2() just installed. */
TF_UNUSED
static void ts_child_init(void)
{
    (void)signal(SIGPIPE, SIG_DFL);
}

TF_UNUSED
static void ts_child_close_pipe(int fd)
{
    if (fd > STDERR_FILENO)
        (void)close(fd);
}

TF_UNUSED
static void ts_close_fd(int *fd)
{
    if (*fd >= 0) {
        (void)close(*fd);
        *fd = -1;
    }
}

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
    if (cap == NULL) {
        errno = EINVAL;
        return -1;
    }
    cap->saved_fd = -1;
    cap->pipefd[0] = -1;
    cap->pipefd[1] = -1;

    fflush(stdout);
    cap->saved_fd = dup(STDOUT_FILENO);
    if (cap->saved_fd < 0)
        return -1;

    if (pipe(cap->pipefd) != 0) {
        int saved = errno;

        ts_close_fd(&cap->saved_fd);
        errno = saved;
        return -1;
    }
    if (dup2(cap->pipefd[1], STDOUT_FILENO) < 0) {
        int saved = errno;

        ts_close_fd(&cap->saved_fd);
        ts_close_fd(&cap->pipefd[0]);
        ts_close_fd(&cap->pipefd[1]);
        errno = saved;
        return -1;
    }
    return 0;
}

/* Restore stdout and copy everything written meanwhile into `out`. */
TF_UNUSED
static int capture_stdout_end(StdoutCapture *cap, char *out, size_t out_cap)
{
    ssize_t total = 0;
    int first_error = 0;

    if (cap == NULL || cap->saved_fd < 0 || cap->pipefd[0] < 0 ||
        (out_cap > 0 && out == NULL)) {
        errno = EINVAL;
        return -1;
    }

    fflush(stdout);
    if (dup2(cap->saved_fd, STDOUT_FILENO) < 0)
        first_error = errno;
    ts_close_fd(&cap->saved_fd);
    ts_close_fd(&cap->pipefd[1]);

    if (out_cap > 0)
        out[0] = '\0';
    while ((size_t)total + 1 < out_cap) {
        ssize_t n = read(cap->pipefd[0], out + total,
                         out_cap - 1 - (size_t)total);

        if (n > 0) {
            total += n;
            continue;
        }
        if (n == 0)
            break;
        if (errno == EINTR)
            continue;
        if (first_error == 0)
            first_error = errno;
        break;
    }
    ts_close_fd(&cap->pipefd[0]);

    if (out_cap > 0)
        out[total] = '\0';
    if (first_error != 0) {
        errno = first_error;
        return -1;
    }
    return (int)total;
}

/* ------------------------------------------------------------------ */
/* Helpers shared by the fork-based runners                           */
/*                                                                    */
/* These blocking variants are kept for simple callers (notably the */
/* child side of the read_line runners, where the parent is        */
/* concurrently draining the pipe).  EINTR is retried; a return of */
/* -1 preserves errno from the failing read/write.                 */
/* ------------------------------------------------------------------ */

TF_UNUSED
static int write_all(int fd, const char *data, size_t length)
{
    size_t written = 0;

    while (written < length) {
        ssize_t n = write(fd, data + written, length - written);

        if (n > 0) {
            written += (size_t)n;
            continue;
        }
        if (n < 0 && errno == EINTR)
            continue;
        if (n == 0)
            errno = EIO;
        return -1;
    }
    return 0;
}

TF_UNUSED
static ssize_t read_all(int fd, char *out, size_t out_cap)
{
    ssize_t total = 0;

    if (out_cap > 0 && out == NULL) {
        errno = EINVAL;
        return -1;
    }
    while ((size_t)total + 1 < out_cap) {
        ssize_t n = read(fd, out + total, out_cap - 1 - (size_t)total);

        if (n > 0) {
            total += n;
            continue;
        }
        if (n == 0)
            break;
        if (errno == EINTR)
            continue;
        return -1;
    }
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

        if (n > 0) {
            got += (size_t)n;
            continue;
        }
        if (n < 0 && errno == EINTR)
            continue;
        if (n == 0)
            errno = EIO;
        return -1;
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* Fork-based shell_run capture                                       */
/* ------------------------------------------------------------------ */

/*
 * Run shell_run() in a child whose stdin yields `input` and whose
 * stdout is captured into `out`.  Returns bytes captured, or -1 on
 * error/timeout (see the timeout policy at the top of this file).
 *
 * Input and output are pumped with poll() against a single deadline
 * and non-blocking fds, so neither a child that never reads its
 * stdin nor one that fills its stdout pipe can hang the test.
 * SIGPIPE is ignored in the parent while pumping (a child exiting
 * early with "exit" must not kill the test process); the previous
 * disposition is restored on every return path and the child
 * resets it to SIG_DFL.
 *
 * timeout_ms: >0 = that many milliseconds, 0 = ARASHOS_TEST_TIMEOUT
 * environment variable or the 5 s default, <0 = no timeout.
 */
TF_UNUSED
static int run_shell_capture_timeout(const char *input, char *out,
                                     size_t out_cap, long timeout_ms)
{
    int inpipe[2] = {-1, -1};
    int outpipe[2] = {-1, -1};
    void (*old_sigpipe)(int);
    long long deadline;
    pid_t pid;
    ssize_t total = 0;
    int status = 0;
    int saved_errno;
    int write_result;
    int write_errno = 0;
    int read_result;
    int reap_result;

    if (input == NULL || (out_cap > 0 && out == NULL)) {
        errno = EINVAL;
        return -1;
    }
    if (out_cap > 0)
        out[0] = '\0';

    deadline = ts_deadline_ms(ts_resolve_timeout_ms(timeout_ms));
    fflush(stdout); /* do not let the child flush a duplicate buffer */
    old_sigpipe = signal(SIGPIPE, SIG_IGN);

    if (pipe(inpipe) != 0) {
        saved_errno = errno;
        goto fail_early;
    }
    if (pipe(outpipe) != 0) {
        saved_errno = errno;
        ts_close_fd(&inpipe[0]);
        ts_close_fd(&inpipe[1]);
        goto fail_early;
    }

    pid = fork();
    if (pid < 0) {
        saved_errno = errno;
        ts_close_fd(&inpipe[0]);
        ts_close_fd(&inpipe[1]);
        ts_close_fd(&outpipe[0]);
        ts_close_fd(&outpipe[1]);
        goto fail_early;
    }

    if (pid == 0) { /* child */
        /* shell_run is declared in shell.h, included by the caller. */
        extern void shell_run(void);

        ts_child_init();
        ts_child_close_pipe(inpipe[1]);
        ts_child_close_pipe(outpipe[0]);
        if (dup2(inpipe[0], STDIN_FILENO) < 0 ||
            dup2(outpipe[1], STDOUT_FILENO) < 0)
            _exit(127);
        ts_child_close_pipe(inpipe[0]);
        ts_child_close_pipe(outpipe[1]);

        shell_run();
        fflush(stdout);
        _exit(0);
    }

    /* parent */
    ts_close_fd(&inpipe[0]);
    ts_close_fd(&outpipe[1]);

    if (ts_set_nonblocking(inpipe[1]) != 0 ||
        ts_set_nonblocking(outpipe[0]) != 0) {
        saved_errno = errno;
        ts_close_fd(&inpipe[1]);
        ts_close_fd(&outpipe[0]);
        (void)ts_kill_and_reap(pid, &status);
        goto fail_early;
    }

    write_result = ts_write_all_timed(inpipe[1], input, strlen(input),
                                      deadline);
    write_errno = errno;
    ts_close_fd(&inpipe[1]);

    if (write_result == 1) { /* input deadline passed: kill + reap */
        ts_close_fd(&outpipe[0]);
        (void)ts_kill_and_reap(pid, &status);
        saved_errno = ETIMEDOUT;
        goto fail_early;
    }

    read_result = ts_read_all_timed(outpipe[0], out, out_cap, deadline,
                                    &total);
    saved_errno = errno;
    if (out_cap > 0)
        out[total] = '\0';
    ts_close_fd(&outpipe[0]);

    if (read_result != 0) {
        (void)ts_kill_and_reap(pid, &status);
        if (read_result == 1)
            saved_errno = ETIMEDOUT;
        goto fail_early;
    }

    reap_result = ts_reap_bounded(pid, deadline, &status);
    if (reap_result == 1) {
        (void)ts_kill_and_reap(pid, &status);
        saved_errno = ETIMEDOUT;
        goto fail_early;
    }
    if (reap_result < 0) {
        saved_errno = errno;
        goto fail_early;
    }

    /* EPIPE while writing is not fatal by itself: a child that ran
       "exit" legitimately stops reading.  The exit status below
       decides.  Any other write error is a hard failure. */
    if (write_result < 0 && write_errno != EPIPE) {
        saved_errno = write_errno;
        goto fail_early;
    }
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        saved_errno = EIO;
        goto fail_early;
    }

    if (old_sigpipe != SIG_ERR)
        (void)signal(SIGPIPE, old_sigpipe);
    return (int)total;

fail_early:
    if (old_sigpipe != SIG_ERR)
        (void)signal(SIGPIPE, old_sigpipe);
    errno = saved_errno;
    return -1;
}

TF_UNUSED
static int run_shell_capture(const char *input, char *out, size_t out_cap)
{
    return run_shell_capture_timeout(input, out, out_cap, 0);
}

/* ------------------------------------------------------------------ */
/* Fork-based platform_read_line capture                              */
/* ------------------------------------------------------------------ */

typedef struct {
    PlatformStatus status;
    size_t length;
    char buffer[128];
} ReadResult;

/*
 * Both runners below share the timeout/cleanup policy of
 * run_shell_capture_timeout() (environment/default deadline) and
 * return -1 with errno set on error or timeout, 0 on success.
 * A capacity above sizeof(ReadResult.buffer) is rejected with
 * EINVAL instead of overflowing the child's 128-byte buffer.
 */

/* Read exactly one line from scripted stdin, in a forked child. */
TF_UNUSED
static int run_read_line_once(const char *input, size_t capacity,
                              ReadResult *result)
{
    int inpipe[2] = {-1, -1};
    int respipe[2] = {-1, -1};
    void (*old_sigpipe)(int);
    long long deadline;
    pid_t pid;
    int status = 0;
    int saved_errno;
    int write_result;
    int read_result;
    int reap_result;

    if (result == NULL || input == NULL || capacity == 0 ||
        capacity > sizeof(result->buffer)) {
        errno = EINVAL;
        return -1;
    }
    memset(result, 0, sizeof(*result));

    deadline = ts_deadline_ms(ts_resolve_timeout_ms(0));
    fflush(stdout);
    old_sigpipe = signal(SIGPIPE, SIG_IGN);

    if (pipe(inpipe) != 0) {
        saved_errno = errno;
        goto fail_early;
    }
    if (pipe(respipe) != 0) {
        saved_errno = errno;
        ts_close_fd(&inpipe[0]);
        ts_close_fd(&inpipe[1]);
        goto fail_early;
    }

    pid = fork();
    if (pid < 0) {
        saved_errno = errno;
        ts_close_fd(&inpipe[0]);
        ts_close_fd(&inpipe[1]);
        ts_close_fd(&respipe[0]);
        ts_close_fd(&respipe[1]);
        goto fail_early;
    }

    if (pid == 0) { /* child */
        ReadResult r;
        char buf[128];
        int write_status;

        memset(&r, 0, sizeof(r));
        memset(buf, 0, sizeof(buf));
        r.length = 999; /* sentinel: catches a callee that never sets it */

        ts_child_init();
        ts_child_close_pipe(inpipe[1]);
        ts_child_close_pipe(respipe[0]);
        if (dup2(inpipe[0], STDIN_FILENO) < 0)
            _exit(127);
        ts_child_close_pipe(inpipe[0]);

        r.status = platform_read_line(buf, capacity, &r.length);
        /* Only the first capacity-1 (+ NUL) bytes can be meaningful. */
        memcpy(r.buffer, buf, sizeof(r.buffer) - 1);
        r.buffer[sizeof(r.buffer) - 1] = '\0';

        write_status = write_all(respipe[1], (const char *)&r, sizeof(r));
        _exit(write_status == 0 ? 0 : 127);
    }

    /* parent */
    ts_close_fd(&inpipe[0]);
    ts_close_fd(&respipe[1]);

    if (ts_set_nonblocking(inpipe[1]) != 0 ||
        ts_set_nonblocking(respipe[0]) != 0) {
        saved_errno = errno;
        ts_close_fd(&inpipe[1]);
        ts_close_fd(&respipe[0]);
        (void)ts_kill_and_reap(pid, &status);
        goto fail_early;
    }

    write_result = ts_write_all_timed(inpipe[1], input, strlen(input),
                                      deadline);
    ts_close_fd(&inpipe[1]);

    if (write_result == 1) {
        ts_close_fd(&respipe[0]);
        (void)ts_kill_and_reap(pid, &status);
        saved_errno = ETIMEDOUT;
        goto fail_early;
    }

    read_result = ts_read_exact_timed(respipe[0], result, sizeof(*result),
                                      deadline);
    saved_errno = errno;
    ts_close_fd(&respipe[0]);

    if (read_result != 0) {
        (void)ts_kill_and_reap(pid, &status);
        if (read_result == 1)
            saved_errno = ETIMEDOUT;
        goto fail_early;
    }

    reap_result = ts_reap_bounded(pid, deadline, &status);
    if (reap_result == 1) {
        (void)ts_kill_and_reap(pid, &status);
        saved_errno = ETIMEDOUT;
        goto fail_early;
    }
    if (reap_result < 0) {
        saved_errno = errno;
        goto fail_early;
    }
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        saved_errno = EIO;
        goto fail_early;
    }

    if (old_sigpipe != SIG_ERR)
        (void)signal(SIGPIPE, old_sigpipe);
    return 0;

fail_early:
    if (old_sigpipe != SIG_ERR)
        (void)signal(SIGPIPE, old_sigpipe);
    errno = saved_errno;
    return -1;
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
    int inpipe[2] = {-1, -1};
    int respipe[2] = {-1, -1};
    void (*old_sigpipe)(int);
    long long deadline;
    pid_t pid;
    int status = 0;
    int saved_errno;
    int write_result;
    int read_result;
    int reap_result;

    if (first == NULL || second == NULL || input == NULL ||
        capacity1 == 0 || capacity2 == 0 ||
        capacity1 > sizeof(first->buffer) ||
        capacity2 > sizeof(second->buffer)) {
        errno = EINVAL;
        return -1;
    }
    memset(first, 0, sizeof(*first));
    memset(second, 0, sizeof(*second));

    deadline = ts_deadline_ms(ts_resolve_timeout_ms(0));
    fflush(stdout);
    old_sigpipe = signal(SIGPIPE, SIG_IGN);

    if (pipe(inpipe) != 0) {
        saved_errno = errno;
        goto fail_early;
    }
    if (pipe(respipe) != 0) {
        saved_errno = errno;
        ts_close_fd(&inpipe[0]);
        ts_close_fd(&inpipe[1]);
        goto fail_early;
    }

    pid = fork();
    if (pid < 0) {
        saved_errno = errno;
        ts_close_fd(&inpipe[0]);
        ts_close_fd(&inpipe[1]);
        ts_close_fd(&respipe[0]);
        ts_close_fd(&respipe[1]);
        goto fail_early;
    }

    if (pid == 0) { /* child */
        ReadResult r1;
        ReadResult r2;
        char buf1[128];
        char buf2[128];
        int write_status;

        memset(&r1, 0, sizeof(r1));
        memset(&r2, 0, sizeof(r2));
        memset(buf1, 0, sizeof(buf1));
        memset(buf2, 0, sizeof(buf2));

        ts_child_init();
        ts_child_close_pipe(inpipe[1]);
        ts_child_close_pipe(respipe[0]);
        if (dup2(inpipe[0], STDIN_FILENO) < 0)
            _exit(127);
        ts_child_close_pipe(inpipe[0]);

        r1.status = platform_read_line(buf1, capacity1, &r1.length);
        memcpy(r1.buffer, buf1, sizeof(r1.buffer) - 1);
        r2.status = platform_read_line(buf2, capacity2, &r2.length);
        memcpy(r2.buffer, buf2, sizeof(r2.buffer) - 1);

        write_status = write_all(respipe[1], (const char *)&r1, sizeof(r1));
        if (write_status == 0)
            write_status = write_all(respipe[1], (const char *)&r2,
                                     sizeof(r2));
        _exit(write_status == 0 ? 0 : 127);
    }

    /* parent */
    ts_close_fd(&inpipe[0]);
    ts_close_fd(&respipe[1]);

    if (ts_set_nonblocking(inpipe[1]) != 0 ||
        ts_set_nonblocking(respipe[0]) != 0) {
        saved_errno = errno;
        ts_close_fd(&inpipe[1]);
        ts_close_fd(&respipe[0]);
        (void)ts_kill_and_reap(pid, &status);
        goto fail_early;
    }

    write_result = ts_write_all_timed(inpipe[1], input, strlen(input),
                                      deadline);
    ts_close_fd(&inpipe[1]);

    if (write_result == 1) {
        ts_close_fd(&respipe[0]);
        (void)ts_kill_and_reap(pid, &status);
        saved_errno = ETIMEDOUT;
        goto fail_early;
    }

    read_result = ts_read_exact_timed(respipe[0], first, sizeof(*first),
                                      deadline);
    if (read_result == 0)
        read_result = ts_read_exact_timed(respipe[0], second,
                                          sizeof(*second), deadline);
    saved_errno = errno;
    ts_close_fd(&respipe[0]);

    if (read_result != 0) {
        (void)ts_kill_and_reap(pid, &status);
        if (read_result == 1)
            saved_errno = ETIMEDOUT;
        goto fail_early;
    }

    reap_result = ts_reap_bounded(pid, deadline, &status);
    if (reap_result == 1) {
        (void)ts_kill_and_reap(pid, &status);
        saved_errno = ETIMEDOUT;
        goto fail_early;
    }
    if (reap_result < 0) {
        saved_errno = errno;
        goto fail_early;
    }
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        saved_errno = EIO;
        goto fail_early;
    }

    if (old_sigpipe != SIG_ERR)
        (void)signal(SIGPIPE, old_sigpipe);
    return 0;

fail_early:
    if (old_sigpipe != SIG_ERR)
        (void)signal(SIGPIPE, old_sigpipe);
    errno = saved_errno;
    return -1;
}

#endif /* ARASHOS_TEST_SUPPORT_H */
