#ifndef ZUG_TIME_CONTROL_H
#define ZUG_TIME_CONTROL_H

#include <stdint.h>

#include "zug/types.h"

#ifdef __cplusplus
extern "C" {
#endif

enum {
    ZUG_TIME_CONTROL_DEFAULT_MOVES_TO_GO = 30,
    ZUG_TIME_CONTROL_SAFETY_MARGIN_MS = 50
};

typedef struct ZugTimeControl {
    int64_t white_time_ms;
    int64_t black_time_ms;
    int64_t white_increment_ms;
    int64_t black_increment_ms;
    int64_t moves_to_go;
    ZugColor side_to_move;
} ZugTimeControl;

/* Return a deterministic, bounded budget for the side to move. The selected
 * clock is divided by moves_to_go (or the default horizon), the selected
 * increment is added, and the safety margin is subtracted from the result. */
int64_t zug_time_control_budget_ms(const ZugTimeControl *control);

#ifdef __cplusplus
}
#endif

#endif
