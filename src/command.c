
#include <string.h>

#include "command.h"
#include "version.h"
#include "platform.h"

/* Command functions */
static int cmd_help(int argc, char **argv);
static int cmd_version(int argc, char **argv);
static int cmd_echo(int argc, char **argv);
static int cmd_exit(int argc, char **argv);

/* Command registry */
static const ArashCommand commands[] = {
    {"help",    cmd_help},
    {"version", cmd_version},
    {"echo",    cmd_echo},
    {"exit",    cmd_exit}
};

#define COMMAND_COUNT (sizeof(commands) / sizeof(commands[0]))

/* Show available commands */
static int cmd_help(int argc, char **argv)
{
    (void)argc;
    (void)argv;

    platform_write("Available commands:\n");

    for (size_t i = 0; i < COMMAND_COUNT; i++)
    {
        platform_write("  ");
        platform_write(commands[i].name);
        platform_write("\n");
    }

    return COMMAND_OK;
}

/* Show ArashOS version */
static int cmd_version(int argc, char **argv)
{
    (void)argc;
    (void)argv;

    platform_write("ArashOS " ARASHOS_VERSION "\n");

    return COMMAND_OK;
}

/* Print arguments */
static int cmd_echo(int argc, char **argv)
{
    for (int i = 1; i < argc; i++)
    {
        platform_write(argv[i]);

        if (i < argc - 1)
            platform_write(" ");
    }

    platform_write("\n");

    return COMMAND_OK;
}

/* Exit shell */
static int cmd_exit(int argc, char **argv)
{
    (void)argc;
    (void)argv;

    return COMMAND_EXIT;
}

/* Execute command */
int command_execute(int argc, char **argv)
{
    if (argc <= 0 || argv == NULL || argv[0] == NULL)
        return COMMAND_UNKNOWN;

    for (size_t i = 0; i < COMMAND_COUNT; i++)
    {
        if (strcmp(argv[0], commands[i].name) == 0)
        {
            return commands[i].execute(argc, argv);
        }
    }

    return COMMAND_UNKNOWN;
}
