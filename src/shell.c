
#include <stdio.h>
#include <string.h>

#include "shell.h"
#include "banner.h"
#include "command.h"

#define INPUT_SIZE 256
#define MAX_ARGS 16

void shell_run(void)
{
    char input[INPUT_SIZE];

    banner();

    while (1)
    {
        printf("; ");

        if (fgets(input, sizeof(input), stdin) == NULL)
            break;

        char *argv[MAX_ARGS];
        int argc = 0;

        char *token = strtok(input, " \t\n");

        while (token != NULL && argc < MAX_ARGS)
        {
            argv[argc++] = token;
            token = strtok(NULL, " \t\n");
        }

        if (argc == 0)
            continue;

        int result = command_execute(argc, argv);

        if (result == COMMAND_EXIT)
            break;

        if (result == COMMAND_UNKNOWN)
            printf("Unknown command: %s\n", argv[0]);
    }
}
