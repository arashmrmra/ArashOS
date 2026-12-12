
#include "shell.h"
#include "platform.h"

int main(void)
{
    if (platform_init() != PLATFORM_OK)
        return 1;

    shell_run();

    platform_shutdown();

    return 0;
}
