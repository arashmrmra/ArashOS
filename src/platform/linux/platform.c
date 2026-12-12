
#include <stdio.h>
#include <stddef.h>

#include "platform.h"

/* Initialize Linux backend */
PlatformStatus platform_init(void)
{
    return PLATFORM_OK;
}

/* Write text to standard output */
PlatformStatus platform_write(const char *text)
{
    if (text == NULL)
        return PLATFORM_INVALID_ARGUMENT;

    if (fputs(text, stdout) == EOF)
        return PLATFORM_ERROR;

    if (fflush(stdout) == EOF)
        return PLATFORM_ERROR;

    return PLATFORM_OK;
}

/* Read one line from standard input */
PlatformStatus platform_read_line(
    char *buffer,
    size_t capacity,
    size_t *length
)
{
    if (buffer == NULL || length == NULL || capacity == 0)
        return PLATFORM_INVALID_ARGUMENT;

    *length = 0;

    int ch;
    int overflow = 0;

    while ((ch = getchar()) != '\n' && ch != EOF)
    {
        if (*length + 1 < capacity)
        {
            buffer[*length] = (char)ch;
            (*length)++;
        }
        else
        {
            overflow = 1;
        }
    }

    buffer[*length] = '\0';

    if (ch == EOF)
    {
        if (ferror(stdin))
            return PLATFORM_ERROR;

        if (*length == 0 && !overflow)
            return PLATFORM_EOF;
    }

    if (overflow)
        return PLATFORM_BUFFER_TOO_SMALL;

    return PLATFORM_OK;
}

/* Shutdown Linux backend */
void platform_shutdown(void)
{
    fflush(stdout);
}
