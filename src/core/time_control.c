#include "zug/time_control.h"

#include <assert.h>
#include <limits.h>
#include <stddef.h>

static int64_t clamp_nonnegative(int64_t value)
{
    return value < 0 ? 0 : value;
}

static int64_t add_bounded(int64_t left, int64_t right)
{
    if (right > INT64_MAX - left) {
        return INT64_MAX;
    }
    return left + right;
}

/*
 * Allocate min(remaining, remaining / horizon + increment) - margin, where
 * horizon is moves_to_go or the default horizon. Clamp the result at zero.
 */
int64_t zug_time_control_budget_ms(const ZugTimeControl *control)
{
    int64_t remaining;
    int64_t increment;
    int64_t moves_to_go;
    int64_t base;
    int64_t allocation;

    assert(control != NULL);
    if (control->side_to_move == ZUG_WHITE) {
        remaining = clamp_nonnegative(control->white_time_ms);
        increment = clamp_nonnegative(control->white_increment_ms);
    } else if (control->side_to_move == ZUG_BLACK) {
        remaining = clamp_nonnegative(control->black_time_ms);
        increment = clamp_nonnegative(control->black_increment_ms);
    } else {
        return 0;
    }

    moves_to_go = control->moves_to_go > 0
                      ? control->moves_to_go
                      : ZUG_TIME_CONTROL_DEFAULT_MOVES_TO_GO;
    base = add_bounded(remaining / moves_to_go, increment);
    if (base > remaining) {
        base = remaining;
    }
    allocation = base - ZUG_TIME_CONTROL_SAFETY_MARGIN_MS;
    return allocation > 0 ? allocation : 0;
}
