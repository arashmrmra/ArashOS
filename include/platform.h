
#ifndef ARASHOS_PLATFORM_H
#define ARASHOS_PLATFORM_H

#include <stddef.h>

/* Platform operation results */
typedef enum
{
    PLATFORM_OK = 0,
    PLATFORM_EOF,
    PLATFORM_ERROR,
    PLATFORM_INVALID_ARGUMENT,
    PLATFORM_BUFFER_TOO_SMALL
} PlatformStatus;

/* Initialize platform backend */
PlatformStatus platform_init(void);

/* Write text to standard output */
PlatformStatus platform_write(const char *text);

/* Read one line from standard input */
PlatformStatus platform_read_line(
    char *buffer,
    size_t capacity,
    size_t *length
);

/* Shutdown platform backend */
void platform_shutdown(void);

#endif
