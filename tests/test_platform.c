#define _POSIX_C_SOURCE 200809L

#include <stddef.h>
#include <string.h>

#include "platform.h"
#include "test_framework.h"
#include "test_support.h"

static void test_init_and_shutdown(void)
{
    EXPECT_EQ_INT(platform_init(), PLATFORM_OK);
    /* Shutdown must be safe to call (no crash, no hang). */
    platform_shutdown();
    EXPECT_EQ_INT(platform_init(), PLATFORM_OK);
    platform_shutdown();
}

static void test_write_invalid_argument(void)
{
    EXPECT_EQ_INT(platform_write(NULL), PLATFORM_INVALID_ARGUMENT);
}

static void test_write_output(void)
{
    StdoutCapture cap;
    char out[256];

    EXPECT_EQ_INT(capture_stdout_begin(&cap), 0);
    EXPECT_EQ_INT(platform_write(""), PLATFORM_OK);
    EXPECT_EQ_INT(platform_write("hello platform"), PLATFORM_OK);
    EXPECT(capture_stdout_end(&cap, out, sizeof(out)) >= 0);
    EXPECT_STR_EQ(out, "hello platform");
}

static void test_read_line_invalid_arguments(void)
{
    char buffer[16];
    size_t length = 12345;

    /* These return before touching stdin, so they are safe in-process. */
    EXPECT_EQ_INT(platform_read_line(NULL, sizeof(buffer), &length),
                  PLATFORM_INVALID_ARGUMENT);
    EXPECT_EQ_INT(platform_read_line(buffer, 0, &length),
                  PLATFORM_INVALID_ARGUMENT);
    EXPECT_EQ_INT(platform_read_line(buffer, sizeof(buffer), NULL),
                  PLATFORM_INVALID_ARGUMENT);
}

static void expect_read(const char *input, size_t capacity,
                        PlatformStatus expected_status,
                        const char *expected_buffer,
                        size_t expected_length)
{
    ReadResult r;

    EXPECT_EQ_INT(run_read_line_once(input, capacity, &r), 0);
    EXPECT_EQ_INT(r.status, expected_status);
    EXPECT_EQ_SIZE(r.length, expected_length);
    EXPECT_STR_EQ(r.buffer, expected_buffer);
}

static void test_read_line_basic(void)
{
    expect_read("hello\n", 128, PLATFORM_OK, "hello", 5);
    expect_read("\n", 128, PLATFORM_OK, "", 0);
    /* Spaces (and everything except '\n') are preserved verbatim. */
    expect_read("hello world  \n", 128, PLATFORM_OK, "hello world  ", 13);
    expect_read("a\tb\n", 128, PLATFORM_OK, "a\tb", 3);
}

static void test_read_line_eof(void)
{
    /* Immediate EOF: EOF status, empty NUL-terminated buffer. */
    expect_read("", 128, PLATFORM_EOF, "", 0);
    /* A final line without a trailing newline is still a line. */
    expect_read("no-newline", 128, PLATFORM_OK, "no-newline", 10);
}

static void test_read_line_capacity_boundaries(void)
{
    /* Length exactly capacity-1 fits. */
    expect_read("abc\n", 4, PLATFORM_OK, "abc", 3);
    /* One character more overflows: truncated, NUL-terminated. */
    expect_read("abcd\n", 4, PLATFORM_BUFFER_TOO_SMALL, "abc", 3);
    /* Capacity 2 fits exactly one character. */
    expect_read("x\n", 2, PLATFORM_OK, "x", 1);
    expect_read("xy\n", 2, PLATFORM_BUFFER_TOO_SMALL, "x", 1);
    /* Capacity 1 can hold only the NUL terminator. */
    expect_read("a\n", 1, PLATFORM_BUFFER_TOO_SMALL, "", 0);
    /* An empty line still fits in capacity 1. */
    expect_read("\n", 1, PLATFORM_OK, "", 0);
}

static void test_read_line_overlong_line_is_consumed(void)
{
    ReadResult first;
    ReadResult second;

    /* The over-long first line must be consumed up to its newline so
       the second read starts cleanly at the next line. */
    EXPECT_EQ_INT(run_read_line_twice("abcd\nnext\n", 4, 128,
                                      &first, &second),
                  0);
    EXPECT_EQ_INT(first.status, PLATFORM_BUFFER_TOO_SMALL);
    EXPECT_EQ_SIZE(first.length, 3);
    EXPECT_STR_EQ(first.buffer, "abc");

    EXPECT_EQ_INT(second.status, PLATFORM_OK);
    EXPECT_EQ_SIZE(second.length, 4);
    EXPECT_STR_EQ(second.buffer, "next");
}

static void test_read_line_sequential_lines(void)
{
    ReadResult first;
    ReadResult second;

    EXPECT_EQ_INT(run_read_line_twice("first\nsecond\n", 128, 128,
                                      &first, &second),
                  0);
    EXPECT_EQ_INT(first.status, PLATFORM_OK);
    EXPECT_STR_EQ(first.buffer, "first");
    EXPECT_EQ_INT(second.status, PLATFORM_OK);
    EXPECT_STR_EQ(second.buffer, "second");
}

int main(void)
{
    RUN_TEST(test_init_and_shutdown);
    RUN_TEST(test_write_invalid_argument);
    RUN_TEST(test_write_output);
    RUN_TEST(test_read_line_invalid_arguments);
    RUN_TEST(test_read_line_basic);
    RUN_TEST(test_read_line_eof);
    RUN_TEST(test_read_line_capacity_boundaries);
    RUN_TEST(test_read_line_overlong_line_is_consumed);
    RUN_TEST(test_read_line_sequential_lines);
    return tf_summary("test_platform");
}
