
#include "banner.h"
#include "version.h"
#include "platform.h"

void banner(void)
{
    platform_write("This is ArashOS\n");
    platform_write("ArashOS " ARASHOS_VERSION "\n");
    platform_write("\n");
}
