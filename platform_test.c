
#include <stdio.h>
#include "platform.h"

int main(void)
{
    char buffer[32];
    size_t length = 0;

    if (platform_init() != PLATFORM_OK)
    {
        printf("Platform initialization failed.\n");
        return 1;
    }

    platform_write("ArashOS Platform Test\n");
    platform_write("Enter something: ");

    PlatformStatus status =
        platform_read_line(buffer, sizeof(buffer), &length);

    if (status == PLATFORM_OK)
    {
        printf("Input: %s\n", buffer);
        printf("Length: %zu\n", length);
    }
    else
    {
        printf("Input failed. Status: %d\n", status);
    }

    platform_shutdown();

    return 0;
}

