#include <stdio.h>
#include "../include/banner.h"
#include "../include/types.h"

U0 shell_init(U0) {
    banner();
    U1 input[100];
    while (1) {
        printf("; ");

        if (fgets(input, sizeof(input), stdin) == NULL)
            break;

        printf("%s", input);
    }
}