#include "banner.h"
#include "version.h"
#include <stdio.h>

void banner(void) {
    printf("This is ArashOS\n");
    printf("ArashOS %s\n", ARASHOS_VERSION);
    printf("\n");
}