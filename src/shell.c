#include <stdio.h>

#include "shell.h"
#include "banner.h"

void shell_run(void)
{
    char input[100];

    banner();

    while (1)
    {
        printf("; ");

        if (fgets(input, sizeof(input), stdin) == NULL)
            break;

        printf("%s", input);
    }
}