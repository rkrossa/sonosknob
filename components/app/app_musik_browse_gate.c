// app_musik_browse_gate.c — see app_musik_browse_gate.h.
#include "app_musik_browse_gate.h"

bool app_musik_browse_should_start(bool already_started, size_t player_count) {
    return !already_started && player_count > 0;
}
