#ifndef ARASHOS_TEST_FRAMEWORK_H
#define ARASHOS_TEST_FRAMEWORK_H

/*
 * Minimal, dependency-free test framework (header-only).
 *
 * Each test binary is a single .c file that includes this header,
 * defines test functions using the EXPECT_* macros, and ends with
 * tf_summary().  Counters are `static` and every test binary is a
 * single translation unit, so no extra .c file / linker state is
 * needed.
 */

#include <stdio.h>
#include <string.h>

typedef void (*TfTestFn)(void);

static int tf_checks;
static int tf_failures;
static const char *tf_current_test = "(none)";

#define TF_UNUSED __attribute__((unused))

TF_UNUSED
static void tf_run(const char *name, TfTestFn fn)
{
    int failures_before = tf_failures;

    if (fn == NULL) {
        tf_checks++;
        tf_failures++;
        fprintf(stderr, "  FAIL %s: NULL test function\n", name);
        printf("FAIL %s\n", name);
        return;
    }

    tf_current_test = name;
    fn();
    printf("%s %s\n", (tf_failures == failures_before) ? "PASS" : "FAIL", name);
    tf_current_test = "(none)";
}

#define RUN_TEST(fn) tf_run(#fn, fn)

#define EXPECT(cond)                                                        \
    do {                                                                    \
        tf_checks++;                                                        \
        if (!(cond)) {                                                      \
            tf_failures++;                                                  \
            fprintf(stderr, "  FAIL %s [%s:%d]: %s\n",                      \
                    tf_current_test, __FILE__, __LINE__, #cond);            \
        }                                                                   \
    } while (0)

#define EXPECT_EQ_INT(actual, expected)                                     \
    do {                                                                    \
        long long tf_a_ = (long long)(actual);                              \
        long long tf_e_ = (long long)(expected);                            \
        tf_checks++;                                                        \
        if (tf_a_ != tf_e_) {                                               \
            tf_failures++;                                                  \
            fprintf(stderr,                                                 \
                    "  FAIL %s [%s:%d]: %s is %lld, expected %lld\n",       \
                    tf_current_test, __FILE__, __LINE__,                    \
                    #actual, tf_a_, tf_e_);                                 \
        }                                                                   \
    } while (0)

#define EXPECT_EQ_SIZE(actual, expected)                                    \
    do {                                                                    \
        size_t tf_a_ = (size_t)(actual);                                    \
        size_t tf_e_ = (size_t)(expected);                                  \
        tf_checks++;                                                        \
        if (tf_a_ != tf_e_) {                                               \
            tf_failures++;                                                  \
            fprintf(stderr,                                                 \
                    "  FAIL %s [%s:%d]: %s is %zu, expected %zu\n",         \
                    tf_current_test, __FILE__, __LINE__,                    \
                    #actual, tf_a_, tf_e_);                                 \
        }                                                                   \
    } while (0)

#define EXPECT_STR_EQ(actual, expected)                                     \
    do {                                                                    \
        const char *tf_a_ = (actual);                                       \
        const char *tf_e_ = (expected);                                     \
        tf_checks++;                                                        \
        if (tf_a_ == NULL || tf_e_ == NULL || strcmp(tf_a_, tf_e_) != 0) { \
            tf_failures++;                                                  \
            fprintf(stderr,                                                 \
                    "  FAIL %s [%s:%d]: expected \"%s\", got \"%s\"\n",      \
                    tf_current_test, __FILE__, __LINE__,                    \
                    tf_e_ ? tf_e_ : "(null)", tf_a_ ? tf_a_ : "(null)");    \
        }                                                                   \
    } while (0)

#define EXPECT_CONTAINS(haystack, needle)                                   \
    do {                                                                    \
        const char *tf_h_ = (haystack);                                     \
        const char *tf_n_ = (needle);                                       \
        tf_checks++;                                                        \
        if (tf_h_ == NULL || tf_n_ == NULL || strstr(tf_h_, tf_n_) == NULL) { \
            tf_failures++;                                                  \
            fprintf(stderr,                                                 \
                    "  FAIL %s [%s:%d]: output does not contain \"%s\"\n"   \
                    "  --- output ---\n%s\n  --- end ---\n",                \
                    tf_current_test, __FILE__, __LINE__,                    \
                    tf_n_ ? tf_n_ : "(null)", tf_h_ ? tf_h_ : "(null)");    \
        }                                                                   \
    } while (0)

#define EXPECT_NOT_CONTAINS(haystack, needle)                               \
    do {                                                                    \
        const char *tf_h_ = (haystack);                                     \
        const char *tf_n_ = (needle);                                       \
        tf_checks++;                                                        \
        if (tf_h_ == NULL || tf_n_ == NULL || strstr(tf_h_, tf_n_) != NULL) { \
            tf_failures++;                                                  \
            fprintf(stderr,                                                 \
                    "  FAIL %s [%s:%d]: output unexpectedly contains \"%s\"\n" \
                    "  --- output ---\n%s\n  --- end ---\n",                \
                    tf_current_test, __FILE__, __LINE__,                    \
                    tf_n_ ? tf_n_ : "(null)", tf_h_ ? tf_h_ : "(null)");    \
        }                                                                   \
    } while (0)

/* Print the suite summary; returns 0 on success, 1 on any failure. */
TF_UNUSED
static int tf_summary(const char *suite)
{
    printf("%s: %d checks, %d failure(s)\n", suite, tf_checks, tf_failures);
    return tf_failures ? 1 : 0;
}

#endif /* ARASHOS_TEST_FRAMEWORK_H */
