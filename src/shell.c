
#include <string.h>

#include "shell.h"
#include "banner.h"
#include "command.h"
#include "platform.h"

#define INPUT_SIZE 256
#define MAX_ARGS 16

void shell_run(void)
{
    char input[INPUT_SIZE];

    banner();

    while (1)
    {
        char *argv[MAX_ARGS];
        int argc = 0;
        size_t length = 0;

        platform_write("; ");

        PlatformStatus status =
            platform_read_line(input, sizeof(input), &length);

        if (status == PLATFORM_EOF)
            break;

        if (status == PLATFORM_BUFFER_TOO_SMALL)
        {
            platform_write("Error: input too long.\n");
            continue;
        }

        if (status != PLATFORM_OK)
        {
            platform_write("Error: input failed.\n");
            break;
        }

        char *token = strtok(input, " \t");

        while (token != NULL && argc < MAX_ARGS)
        {
            argv[argc++] = token;
            token = strtok(NULL, " \t");
        }

        if (argc == 0)
            continue;

        int result = command_execute(argc, argv);

        if (result == COMMAND_EXIT)
            break;

        if (result == COMMAND_UNKNOWN)
        {
            platform_write("Unknown command: ");
            platform_write(argv[0]);
            platform_write("\n");
        }
    }
}
