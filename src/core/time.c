#include "zug/time.h"

#include <stdio.h>
#include <stdlib.h>
#include <time.h>

int64_t zug_time_monotonic_ms(void)
{
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) {
        fputs("zug: clock_gettime(CLOCK_MONOTONIC) failed\n", stderr);
        abort();
    }

    return (int64_t)now.tv_sec * INT64_C(1000) + now.tv_nsec / INT64_C(1000000);
}
