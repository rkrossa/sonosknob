#pragma once
// power_drain_log — the ESP-IDF side of power_drain.h: the `drain` partition and the NVS armed
// flag, no decision logic (power_drain.c owns that, host-tested).
//
// The run it serves: the owner charges the knob, sends one `power drain arm`, pulls the cable
// and walks away. The knob samples itself once a second until the cell dies, holding itself
// awake the whole time, and the curve is read back after the cable goes in again.
//
// Why a partition and not NVS: a sample is one 8-byte write into an already-erased region, so
// nothing is rewritten and there is no entry cap. The predecessor rewrote a 64-entry NVS blob
// whole on every sample and filled mid-run.
//
// Why the armed flag is in NVS and the cursor is not: the flag has to survive the brownout that
// ends the run, so a later boot can tell a real run from bench noise — and it changes twice per
// run, not once per second. The cursor is recovered instead by binary-searching the partition
// for the first erased record (power_drain_find_cursor), which costs ~16 reads once per boot
// and keeps a sample down to that single 8-byte write.
//
// Reading the dump: uptime_ms is this boot's clock, not the run's. The run is meant to end with
// the cell dying, and the cable that is then plugged back in reboots the knob — which is still
// armed, so it keeps appending, now with uptime counting from zero again. That break in
// monotonicity is where the knob died; everything after it is the recharge. Flash order is the
// true order throughout. Send `power drain clear` once the run has been read, or the recharge
// will go on filling the partition at a record a second.
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "power_drain.h"

// Call once after nvs_flash_init(). Finds the partition, reads the armed flag and recovers the
// write cursor from what is already on flash.
void power_drain_log_init(void);

// Call once per app tick with this tick's filtered mv, uptime, cable answer and elapsed ms.
// Samples at POWER_DRAIN_SAMPLE_MS while armed; does nothing at all while disarmed.
void power_drain_log_tick(int mv, uint32_t uptime_ms, bool on_cable, uint32_t elapsed_ms);

// True while a run is armed — including after the brownout that ended one, until `clear`.
bool power_drain_log_armed(void);

// How many records the current run has written.
uint32_t power_drain_log_count(void);

// `power drain arm`: erases the whole partition, resets the cursor to 0 and sets the NVS flag.
// The erase takes seconds — call it off the LVGL thread. False if the partition or NVS failed.
bool power_drain_log_arm(void);

// `power drain clear`: erases the partition and clears the flag. Same threading note.
bool power_drain_log_clear(void);

// Reads up to `max` records starting at `first` into `out`, stopping early at the end of the
// run (an erased or torn record). Returns how many were decoded; a short answer means the run
// ended inside this window. Lets the dump stream the partition a chunk at a time rather than
// holding 65536 records in RAM.
size_t power_drain_log_read(uint32_t first, power_drain_record_t *out, size_t max);
