#pragma once
// power_drain — the pure half of the unattended discharge recorder. The owner charges the knob,
// sends one `power drain arm`, pulls the cable and walks away; the knob records itself flat and
// the run is read back after the cable goes in again. Nobody keeps the display awake, so none of
// this may depend on a human being there.
//
// What lives here: the record's byte layout, the once-a-second cadence, the "armed and on
// battery means never sleep" rule, and the cursor recovery that lets a run survive the battery
// dying mid-sample. No ESP-IDF — host-tested in test/host/test_power_drain.c. The `drain`
// partition and the NVS armed flag live in power_drain_log.c, the same "decide" vs "do" split
// power_idle.h / power_idle_sleep.c already uses.
//
// Append-only by design. The partition is erased once at arm time and fixed-size records are
// then written straight into the erased region, so a sample costs one 8-byte write and nothing
// is ever rewritten. The predecessor kept a 64-entry NVS blob and rewrote it whole every time;
// that cap is what filled and stopped a run halfway.
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// One record on flash: uptime_ms (u32) + mv (u16) + flags (u16), little-endian.
#define POWER_DRAIN_RECORD_BYTES 8

// The `drain` partition (partitions.csv). 512 KB / 8 B = 65536 records = ~18 h at 1 Hz, which is
// past any plausible runtime — deliberate headroom, not a budget to spend.
#define POWER_DRAIN_PARTITION_BYTES (512u * 1024u)
#define POWER_DRAIN_CAPACITY        (POWER_DRAIN_PARTITION_BYTES / POWER_DRAIN_RECORD_BYTES)

// One sample a second while armed, on the cable as well as on the battery: the charge-up is
// half of what the curve has to show.
#define POWER_DRAIN_SAMPLE_MS 1000u

#define POWER_DRAIN_FLAG_ON_CABLE 0x0001u

// A stored reading is clamped to this, so an impossible ADC answer is pinned rather than wrapped.
// Reserving 0xFFFF also buys the one case this recorder is built to end in: the brownout kills
// the knob mid-write, leaving a record whose leading bytes are written and whose trailing bytes
// are still erased. Such a torn record carries mv == 0xFFFF, which no real sample can, so the
// dump stops at it instead of reporting a 65 V reading. (The all-0xFF whole-record pattern is
// separately unreachable because flags only ever uses bit 0.)
#define POWER_DRAIN_MV_MAX 0xFFFEu

typedef struct {
    uint32_t uptime_ms;
    uint16_t mv;
    uint16_t flags;
} power_drain_record_t;

// Builds this second's record, clamping a reading the ADC could not really have produced into
// POWER_DRAIN_MV_MAX (and a negative one to 0) rather than letting it wrap.
power_drain_record_t power_drain_make(uint32_t uptime_ms, int mv, bool on_cable);

bool power_drain_on_cable(const power_drain_record_t *rec);

void power_drain_encode(const power_drain_record_t *rec, uint8_t out[POWER_DRAIN_RECORD_BYTES]);

// True for the all-0xFF pattern an erased, never-written record reads back as.
bool power_drain_record_is_erased(const uint8_t in[POWER_DRAIN_RECORD_BYTES]);

// Decodes one record. False — leaving *out untouched — for anything that is not a whole sample:
// the erased pattern, and a record torn by the brownout mid-write (mv above POWER_DRAIN_MV_MAX).
// Both mean the dump's end of run, neither is an error.
bool power_drain_decode(const uint8_t in[POWER_DRAIN_RECORD_BYTES], power_drain_record_t *out);

// The sampling clock. The app tick is not 1 Hz, so the cadence is accumulated here rather than
// assumed. A tick long enough to cover several sample slots still yields one sample and resets:
// the run wants an even trace, never a burst catching up after a stall.
typedef struct {
    uint32_t ms_since_sample;
} power_drain_cadence_t;

bool power_drain_cadence_tick(power_drain_cadence_t *cadence, uint32_t elapsed_ms);

// Whether this sample is written at all. Disarmed writes nothing; a full partition stops rather
// than wrapping, so the start of the run — the part that cost a whole discharge — is never the
// part overwritten.
bool power_drain_should_record(bool armed, uint32_t records_written);

// While a run is armed and the knob is on battery it must hold itself awake for the whole
// discharge: no dim, no dark, no light sleep. That is the measurement. On the cable, armed or
// not, normal idle behaviour stands.
bool power_drain_inhibit_idle(bool armed, bool on_cable);

// Recovers the write cursor by binary search over a monotone predicate: every record below the
// cursor is written, every record from it up is erased. Recovering it this way, rather than
// persisting a counter, is what keeps a sample down to one 8-byte flash write and lets a run
// that ended in a brownout still be read back whole. Returns `capacity` when the region is full.
uint32_t power_drain_find_cursor(uint32_t capacity, bool (*is_erased)(uint32_t index, void *ctx),
                                 void *ctx);
