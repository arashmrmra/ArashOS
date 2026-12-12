#define _POSIX_C_SOURCE 200809L

#include <stddef.h>
#include <string.h>

#include "shell.h"
#include "test_framework.h"
#include "test_support.h"
#include "version.h"

/*
 * shell_run() is exercised end-to-end in a forked child with
 * scripted stdin (see run_shell_capture in test_support.h), so each
 * scenario gets a fresh shell and a fresh stdin buffer.
 */

static char out[8192];

static void run_input(const char *input)
{
    EXPECT(run_shell_capture(input, out, sizeof(out)) >= 0);
}

static void test_banner_and_prompt(void)
{
    run_input("exit\n");
    EXPECT_CONTAINS(out, "This is ArashOS\n");
    EXPECT_CONTAINS(out, "ArashOS " ARASHOS_VERSION "\n");
    EXPECT_CONTAINS(out, "; ");
}

static void test_echo(void)
{
    run_input("echo hello world\nexit\n");
    EXPECT_CONTAINS(out, "hello world\n");
}

static void test_version_and_help(void)
{
    run_input("version\nhelp\nexit\n");
    EXPECT_CONTAINS(out, "ArashOS " ARASHOS_VERSION "\n");
    EXPECT_CONTAINS(out, "Available commands:");
    EXPECT_CONTAINS(out, "  echo\n");
}

static void test_unknown_command(void)
{
    run_input("unknowncmd\nexit\n");
    EXPECT_CONTAINS(out, "Unknown command: unknowncmd\n");
}

static void test_unknown_command_with_args(void)
{
    /* Only argv[0] is reported, not the whole line. */
    run_input("foobar one two\nexit\n");
    EXPECT_CONTAINS(out, "Unknown command: foobar\n");
}

static void test_empty_and_whitespace_lines_are_ignored(void)
{
    run_input("\n   \n\t\necho still-alive\nexit\n");
    EXPECT_CONTAINS(out, "still-alive\n");
    EXPECT_NOT_CONTAINS(out, "Unknown command");
}

static void test_whitespace_splitting(void)
{
    /* Runs of spaces/tabs collapse into single separators. */
    run_input("echo   spaced\tout\nexit\n");
    EXPECT_CONTAINS(out, "spaced out\n");
}

static void test_eof_terminates_shell(void)
{
    /* No `exit`: EOF alone must end shell_run (the capture helper
       only returns once the child has exited). */
    run_input("echo bye\n");
    EXPECT_CONTAINS(out, "bye\n");
}

static void test_exit_ignores_following_input(void)
{
    run_input("exit\necho never\n");
    EXPECT_NOT_CONTAINS(out, "never\n");
}

static void test_input_too_long(void)
{
    static char input[1024];
    size_t pos = 0;
    size_t i;

    /* 300 chars exceeds the shell's 256-byte input buffer. */
    for (i = 0; i < 300; i++)
        input[pos++] = 'a';
    memcpy(input + pos, "\necho after\nexit\n", 18);
    pos += 18;
    input[pos] = '\0';

    run_input(input);
    EXPECT_CONTAINS(out, "Error: input too long.\n");
    /* The rest of the over-long line is discarded, not re-parsed
       as a (bogus) command, and the shell keeps running. */
    EXPECT_NOT_CONTAINS(out, "Unknown command");
    EXPECT_CONTAINS(out, "after\n");
}

int main(void)
{
    RUN_TEST(test_banner_and_prompt);
    RUN_TEST(test_echo);
    RUN_TEST(test_version_and_help);
    RUN_TEST(test_unknown_command);
    RUN_TEST(test_unknown_command_with_args);
    RUN_TEST(test_empty_and_whitespace_lines_are_ignored);
    RUN_TEST(test_whitespace_splitting);
    RUN_TEST(test_eof_terminates_shell);
    RUN_TEST(test_exit_ignores_following_input);
    RUN_TEST(test_input_too_long);
    return tf_summary("test_shell");
}
