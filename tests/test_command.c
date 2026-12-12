#define _POSIX_C_SOURCE 200809L

#include <stddef.h>

#include "command.h"
#include "platform.h"
#include "test_framework.h"
#include "test_support.h"
#include "version.h"

/* Discard whatever a command writes and return its status code. */
static int execute_quietly(int argc, char **argv)
{
    StdoutCapture cap;
    char sink[1024];
    int result = COMMAND_UNKNOWN;

    if (capture_stdout_begin(&cap) == 0) {
        result = command_execute(argc, argv);
        (void)capture_stdout_end(&cap, sink, sizeof(sink));
    }
    return result;
}

static void test_invalid_arguments(void)
{
    char *valid[] = {"help", NULL};
    char *null_name[] = {NULL};

    EXPECT_EQ_INT(command_execute(0, valid), COMMAND_UNKNOWN);
    EXPECT_EQ_INT(command_execute(-1, valid), COMMAND_UNKNOWN);
    EXPECT_EQ_INT(command_execute(0, NULL), COMMAND_UNKNOWN);
    EXPECT_EQ_INT(command_execute(1, NULL), COMMAND_UNKNOWN);
    EXPECT_EQ_INT(command_execute(1, null_name), COMMAND_UNKNOWN);
}

static void test_unknown_commands(void)
{
    char *unknown[] = {"foobar", NULL};
    char *empty[] = {"", NULL};
    char *upper_help[] = {"HELP", NULL};
    char *mixed_echo[] = {"Echo", "hi", NULL};
    char *exit_plus[] = {"exit-now", NULL};

    EXPECT_EQ_INT(command_execute(1, unknown), COMMAND_UNKNOWN);
    EXPECT_EQ_INT(command_execute(1, empty), COMMAND_UNKNOWN);
    /* Command names are case-sensitive. */
    EXPECT_EQ_INT(command_execute(1, upper_help), COMMAND_UNKNOWN);
    EXPECT_EQ_INT(command_execute(2, mixed_echo), COMMAND_UNKNOWN);
    EXPECT_EQ_INT(command_execute(1, exit_plus), COMMAND_UNKNOWN);
}

static void test_exit_command(void)
{
    char *exit_cmd[] = {"exit", NULL};
    char *exit_args[] = {"exit", "now", NULL};

    EXPECT_EQ_INT(execute_quietly(1, exit_cmd), COMMAND_EXIT);
    /* Extra arguments do not change exit behaviour. */
    EXPECT_EQ_INT(execute_quietly(2, exit_args), COMMAND_EXIT);
}

static void test_help_command(void)
{
    StdoutCapture cap;
    char out[1024];
    char *help[] = {"help", NULL};
    char *help_args[] = {"help", "extra", NULL};
    int result;

    EXPECT_EQ_INT(capture_stdout_begin(&cap), 0);
    result = command_execute(1, help);
    EXPECT(capture_stdout_end(&cap, out, sizeof(out)) >= 0);

    EXPECT_EQ_INT(result, COMMAND_OK);
    EXPECT_CONTAINS(out, "Available commands:");
    EXPECT_CONTAINS(out, "  help\n");
    EXPECT_CONTAINS(out, "  version\n");
    EXPECT_CONTAINS(out, "  echo\n");
    EXPECT_CONTAINS(out, "  exit\n");

    /* Arguments are ignored. */
    EXPECT_EQ_INT(execute_quietly(2, help_args), COMMAND_OK);
}

static void test_version_command(void)
{
    StdoutCapture cap;
    char out[1024];
    char expected[64];
    char *version[] = {"version", NULL};
    int result;

    (void)snprintf(expected, sizeof(expected), "ArashOS %s\n",
                   ARASHOS_VERSION);

    EXPECT_EQ_INT(capture_stdout_begin(&cap), 0);
    result = command_execute(1, version);
    EXPECT(capture_stdout_end(&cap, out, sizeof(out)) >= 0);

    EXPECT_EQ_INT(result, COMMAND_OK);
    EXPECT_STR_EQ(out, expected);
}

static void test_echo_command(void)
{
    StdoutCapture cap;
    char out[1024];
    char *echo_none[] = {"echo", NULL};
    char *echo_one[] = {"echo", "hello", NULL};
    char *echo_many[] = {"echo", "hello", "big", "world", NULL};
    int result;

    /* No arguments: just a newline. */
    EXPECT_EQ_INT(capture_stdout_begin(&cap), 0);
    result = command_execute(1, echo_none);
    EXPECT(capture_stdout_end(&cap, out, sizeof(out)) >= 0);
    EXPECT_EQ_INT(result, COMMAND_OK);
    EXPECT_STR_EQ(out, "\n");

    /* One argument. */
    EXPECT_EQ_INT(capture_stdout_begin(&cap), 0);
    result = command_execute(2, echo_one);
    EXPECT(capture_stdout_end(&cap, out, sizeof(out)) >= 0);
    EXPECT_EQ_INT(result, COMMAND_OK);
    EXPECT_STR_EQ(out, "hello\n");

    /* Arguments are joined with single spaces. */
    EXPECT_EQ_INT(capture_stdout_begin(&cap), 0);
    result = command_execute(4, echo_many);
    EXPECT(capture_stdout_end(&cap, out, sizeof(out)) >= 0);
    EXPECT_EQ_INT(result, COMMAND_OK);
    EXPECT_STR_EQ(out, "hello big world\n");
}

int main(void)
{
    RUN_TEST(test_invalid_arguments);
    RUN_TEST(test_unknown_commands);
    RUN_TEST(test_exit_command);
    RUN_TEST(test_help_command);
    RUN_TEST(test_version_command);
    RUN_TEST(test_echo_command);
    return tf_summary("test_command");
}
