#ifndef ZUG_TIME_H
#define ZUG_TIME_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Return nonnegative CLOCK_MONOTONIC milliseconds on the supported Linux
 * target. A clock failure is reported to stderr and terminates the process;
 * wall-clock fallback is intentionally not used. */
int64_t zug_time_monotonic_ms(void);

#ifdef __cplusplus
}
#endif

#endif
