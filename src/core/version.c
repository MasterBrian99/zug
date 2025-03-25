#include "zug/version.h"

int zug_version_major(void)
{
    return ZUG_VERSION_MAJOR;
}

int zug_version_minor(void)
{
    return ZUG_VERSION_MINOR;
}

int zug_version_patch(void)
{
    return ZUG_VERSION_PATCH;
}

const char *zug_version_string(void)
{
    return ZUG_VERSION_STRING;
}
