#define _POSIX_C_SOURCE 200809L

/*
 * Core / header tests: banner output, version macros, shared types,
 * and include guards (every header is included twice on purpose).
 */

#include "banner.h"
#include "banner.h"
#include "command.h"
#include "command.h"
#include "platform.h"
#include "platform.h"
#include "shell.h"
#include "shell.h"
#include "types.h"
#include "types.h"
#include "version.h"
#include "version.h"

#include <stddef.h>
#include <string.h>

#include "test_framework.h"
#include "test_support.h"

static void test_banner_output(void)
{
    StdoutCapture cap;
    char out[1024];
    char expected[128];

    (void)snprintf(expected, sizeof(expected),
                   "This is ArashOS\nArashOS %s\n\n", ARASHOS_VERSION);

    EXPECT_EQ_INT(capture_stdout_begin(&cap), 0);
    banner();
    EXPECT(capture_stdout_end(&cap, out, sizeof(out)) >= 0);
    EXPECT_STR_EQ(out, expected);
}

static void test_version_macros(void)
{
    char formatted[32];

    EXPECT_EQ_INT(ARASHOS_VERSION_MAJOR, 0);
    EXPECT_EQ_INT(ARASHOS_VERSION_MINOR, 2);
    EXPECT_EQ_INT(ARASHOS_VERSION_PATCH, 0);
    EXPECT(ARASHOS_VERSION != NULL);
    EXPECT(strlen(ARASHOS_VERSION) > 0);

    /* The dotted form inside ARASHOS_VERSION matches the components. */
    (void)snprintf(formatted, sizeof(formatted), "%d.%d.%d",
                   ARASHOS_VERSION_MAJOR, ARASHOS_VERSION_MINOR,
                   ARASHOS_VERSION_PATCH);
    EXPECT_CONTAINS(ARASHOS_VERSION, formatted);
}

static void test_types(void)
{
    U32 value = 0;

    EXPECT_EQ_SIZE(sizeof(U32), sizeof(uint32_t));
    EXPECT_EQ_SIZE(sizeof(U32), 4);

    value = 4294967295U; /* UINT32_MAX must fit without truncation */
    EXPECT_EQ_INT(value, 4294967295LL);
    EXPECT_EQ_INT((U32)(value + 1), 0); /* wraps modulo 2^32 */
}

static void test_status_codes(void)
{
    /* Distinct values matter: callers switch on these. */
    EXPECT_EQ_INT(PLATFORM_OK, 0);
    EXPECT(PLATFORM_EOF != PLATFORM_OK);
    EXPECT(PLATFORM_ERROR != PLATFORM_OK);
    EXPECT(PLATFORM_INVALID_ARGUMENT != PLATFORM_OK);
    EXPECT(PLATFORM_BUFFER_TOO_SMALL != PLATFORM_OK);
    EXPECT(PLATFORM_EOF != PLATFORM_ERROR);
    EXPECT(PLATFORM_INVALID_ARGUMENT != PLATFORM_BUFFER_TOO_SMALL);

    EXPECT_EQ_INT(COMMAND_OK, 0);
    EXPECT(COMMAND_EXIT != COMMAND_OK);
    EXPECT(COMMAND_UNKNOWN != COMMAND_OK);
    EXPECT(COMMAND_EXIT != COMMAND_UNKNOWN);
}

int main(void)
{
    RUN_TEST(test_banner_output);
    RUN_TEST(test_version_macros);
    RUN_TEST(test_types);
    RUN_TEST(test_status_codes);
    return tf_summary("test_core");
}
