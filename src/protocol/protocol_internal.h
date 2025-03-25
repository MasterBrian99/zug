#ifndef ZUG_PROTOCOL_INTERNAL_H
#define ZUG_PROTOCOL_INTERNAL_H

#include <stdbool.h>

#include "zug/protocol.h"

bool zug_uci_controller_create_for_session(ZugUciSession *session);
void zug_uci_controller_destroy_for_session(ZugUciSession *session);

#endif
