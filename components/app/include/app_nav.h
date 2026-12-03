#pragma once
// app_nav — pure navigation/decision layer. HOME is the floor: the Now Playing screen for
// model.selected (the Figma design, screen 1 of 5; the old room-picking ring, app_screen_home.c,
// is deleted — app_room_icon.c lives on, shared with the room overlay). CONTROL and GRUPPE, the
// old tap-a-room-then-pick-a-door spine, went the same way: unreachable dead ends, deleted along
// with their screens and app_ring.c (app_screen_control.c/app_screen_gruppe.c, in git history).
// MUSIK/GROUP/QUEUE/VOLUME are each their own door straight off HOME. Owns the sonos_model_t
// plus "where are we" and turns a knob detent or a named tap/control into model calls and
// sonos_intent_t/sonos_intent_batch_t for the caller to execute. No ESP-IDF, no LVGL, no malloc
// — host-unit-testable (test/host/test_app_nav.c). The caller (components/app/app_screen.c) owns
// the real clock and the sonos_ctl_* side effects; this module only decides.
#include "sonos_model.h"
#include "app_list_load_state.h"

typedef enum {
    APP_SURFACE_HOME = 0,  // Now Playing: model.selected's transport + volume, the floor
    APP_SURFACE_MUSIK,     // the current browse list (favorites or playlists) — Now Playing's
                           // Musik door
    APP_SURFACE_GROUP,     // Group rooms (app_screen_group_rooms.h) — a swipe right off HOME
    APP_SURFACE_QUEUE,     // the selected room's own queue (app_screen_queue.h) — a swipe left off HOME
    APP_SURFACE_VOLUME,    // Volume (app_screen_volume.h) — Now Playing's Volumes door
    APP_SURFACE_PROVISION, // Provisioning (app_screen_provision.h) — README item 4 loop 2;
                           // driven by provision_is_active(), not a door/back/swipe like the
                           // rest. Also reachable as a plain door from HOME
                           // (app_nav_door_provision), but left the same way it always was:
                           // provision_is_active() going false (app_nav_provision_sync) is what
                           // actually moves the surface back to HOME, so the caller
                           // (app_screen.c) tears the AP down with provision_stop() first — see
                           // app_nav_door_provision's own doc
    APP_SURFACE_COUNT,
} app_surface_t;

// One knob turn on the Volume screen can touch every room in a group at once (the whole-group
// row), unlike every other sonos_intent_batch_t user here which never exceeds 2 — so this gets
// its own, bigger batch type rather than growing the shared one for everybody else.
typedef struct {
    sonos_intent_t intents[SONOS_MAX_PLAYERS];
    size_t count;
} app_volume_turn_batch_t;

// Apply can mean several joins and leaves at once (sonos_join()'s own leave-then-join included),
// one call per changed room — big enough for every player to both leave an old group and join
// the new one in the same Apply.
#define APP_GROUP_APPLY_CAP (SONOS_MAX_PLAYERS * 2)

typedef struct {
    sonos_intent_t intents[APP_GROUP_APPLY_CAP];
    size_t count;
} app_group_apply_batch_t;

// MUSIK's play-now/add-to-queue choice (app_musik_choice_overlay.h): which option the dial
// currently highlights. A stream offers only PLAY_NOW (app_nav_item_queueable), so the dial
// never reaches ADD_TO_QUEUE for one.
typedef enum {
    APP_MUSIK_CHOICE_PLAY_NOW = 0,
    APP_MUSIK_CHOICE_ADD_TO_QUEUE,
    APP_MUSIK_CHOICE_COUNT,
} app_musik_choice_t;

// Idle period (ms) of no input before app_nav_tick() returns to HOME. 45 s: longer than the
// ~30 s a testctl snapshot takes, so capturing a non-HOME surface never races the timeout.
#define APP_NAV_IDLE_MS 45000

// Room overlay dwell: once the dial has turned since the overlay opened, commit the
// highlighted room this long after the last detent. Every detent restarts the countdown.
#define APP_NAV_ROOM_COMMIT_MS 2000

// Room overlay no-input dismiss: if the dial is never turned after opening, close the
// overlay without committing after this long. Owns room_open's timeout outright — the
// overlay never falls through to the generic APP_NAV_IDLE_MS below (see app_nav_tick).
#define APP_NAV_ROOM_DISMISS_MS 10000

// How often Now Playing's selected room should be re-polled directly (sonos_ctl_refresh_player:
// its own known ip, no SSDP). Frequent and cheap, so the glyph/volume/position catch up to a
// phone-driven change quickly; without this at all, a player's fields are whatever the last
// sweep saw — stale forever after until the next one.
#define APP_NAV_LIGHT_REFRESH_MS 1000

// How often the full household (sonos_ctl_discover: SSDP + topology + every player) is
// re-swept, so a room appearing/disappearing or joining/leaving a group is still noticed. Much
// slower than the light refresh above: a full sweep's SSDP window is seconds, not milliseconds.
#define APP_NAV_FULL_REFRESH_MS 30000

// What app_nav_tick() is signalling the caller to do this tick; either, neither or both may be
// true on the same call.
typedef struct {
    bool light;  // re-poll the selected room directly (sonos_ctl_refresh_player)
    bool full;   // re-run the full household sweep (sonos_ctl_discover)
} app_nav_refresh_t;

typedef struct {
    sonos_model_t model;
    app_surface_t surface;
    bool room_open;         // the room-selector overlay (app_room_overlay.h) is up
    size_t room_cursor;     // index into model.players while room_open; starts at model.selected
    bool room_turned;       // a detent has moved room_cursor since the overlay opened
    uint32_t room_ms;       // room_open's own clock: since last detent if room_turned, else
                             // since the overlay opened; see APP_NAV_ROOM_COMMIT_MS/_DISMISS_MS
    uint32_t idle_ms;       // elapsed since the last input; reset by every nav_* call below
    uint32_t light_refresh_ms;  // elapsed since the last light-refresh signal
    uint32_t full_refresh_ms;   // elapsed since the last full-refresh signal

    // Group rooms (app_screen_group_rooms.h), APP_SURFACE_GROUP only. A draft: ticks change
    // freely while the screen is open and only become real joins/leaves on Apply
    // (app_nav_group_rooms_apply). `rooms_anchor` is Now Playing's room, frozen for the whole
    // visit — it is always "in the group" and never itself a bit in rooms_ticked/_initial.
    size_t rooms_anchor;
    size_t rooms_cursor;                   // knob cursor, index into model.players
    bool rooms_initial[SONOS_MAX_PLAYERS]; // membership when the screen opened (Apply's "was")
    bool rooms_ticked[SONOS_MAX_PLAYERS];  // the draft (Apply's "now")

    // The queue's hold-to-reorder gesture (app_screen_queue.h), APP_SURFACE_QUEUE only. While
    // held, the knob moves the grabbed row instead of the cursor (sonos_queue_move_row) and a
    // tap drops it (app_nav_tap -> sonos_queue_hold_commit); see app_nav_queue_hold.
    bool queue_held;
    size_t queue_hold_origin;  // window index the grab started at, for a cancel to walk back to

    // MUSIK's play-now/add-to-queue sheet (app_musik_choice_overlay.h), APP_SURFACE_MUSIK only.
    // Modal like the room overlay: while open, the dial moves musik_choice_cursor instead of
    // model.cursor (app_nav_knob) and a tap commits whichever option it highlights
    // (app_nav_tap -> tap_musik); the back affordance closes it without committing either
    // (app_nav_back). model.cursor stays put the whole time, so the row the sheet is about never
    // changes out from under it.
    bool musik_choice_open;
    app_musik_choice_t musik_choice_cursor;

    // Volume (app_screen_volume.h), APP_SURFACE_VOLUME only, opened by Now Playing's Volumes
    // door (app_nav_door_volume). `vol_rooms[0..vol_room_count)` is the anchor's own group
    // (app_volume_rooms_list), household indices, built once on entry — same index-based
    // approach as rooms_ticked/rooms_initial above, with the same known limitation: a full
    // household refresh resorts model.players, so a very rare resort mid-visit could point a
    // slot at the wrong room until the screen is reopened. Which row the dial moves is `vol_
    // is_group`/`vol_target`, switched only by a tap (app_nav_volume_tap_row) — never by the
    // dial itself: a volume is a value, not a choice, so the dial always adjusts, never steps
    // a cursor (see app_volume_rooms.h / app_nav_volume_knob).
    size_t vol_rooms[SONOS_MAX_PLAYERS];
    size_t vol_room_count;
    bool vol_is_group;
    size_t vol_target;  // index into vol_rooms; valid only when !vol_is_group
} app_nav_state_t;

// Zero the model, surface = HOME, idle clock = 0.
void app_nav_init(app_nav_state_t *s);

// One knob detent. While the room overlay is open (room_open) this ALWAYS moves room_cursor
// instead of whatever the current surface would otherwise do — the overlay is modal, per
// round-display-ux-navigation's protected layer, so nothing behind it (including HOME's
// volume) sees the knob. Its cursor hard-stops at both ends of the player list
// (app_list_scroll.h) — a list is not a ring. Also marks room_turned and restarts room_ms, so
// app_nav_tick() commits APP_NAV_ROOM_COMMIT_MS after this detent instead of counting toward
// APP_NAV_ROOM_DISMISS_MS. The MUSIK choice sheet (musik_choice_open) is modal the same way:
// this moves musik_choice_cursor between its one or two options (app_nav_item_queueable), hard-
// stopping rather than wrapping, and model.cursor does not move underneath it. Otherwise: HOME
// adjusts model.selected's volume, MUSIK moves its own cursor with the same hard stop as above.
// Resets the idle clock. Returns an intent batch — SET_VOLUME on HOME, empty otherwise.
sonos_intent_batch_t app_nav_knob(app_nav_state_t *s, int dir);

// The one generic commit for whatever the knob is currently pointing at, when the room
// overlay is closed (while it is open, app_screen.c routes taps to the overlay's own
// handlers below instead — see app_nav_room_select). A no-op on HOME: Now Playing's controls
// (play/pause disc, prev/next, chevron, doors) are their own dedicated touch targets below.
// MUSIK, when its choice sheet is closed and the cursor's item is playable
// (app_nav_item_playable), opens it instead of playing straight away (musik_choice_open = true,
// musik_choice_cursor reset to PLAY_NOW) — the owner picks play now or add to queue with the
// dial before this fires again; on an unplayable row this is a no-op and stays on MUSIK exactly
// as before (the caller must render that row disabled, per app_nav_item_playable's own doc, so
// the refusal is visible, not only logged). While the sheet IS open, this instead commits
// whichever option musik_choice_cursor highlights: PLAY_NOW plays the cursor's item
// (sonos_tap_commit: the selected room, routed to its group coordinator by sonos_ctl_action.c)
// and returns to HOME so Now Playing shows what just started; ADD_TO_QUEUE enqueues it
// (sonos_add_to_queue_commit) and stays on MUSIK, since queueing a row is not "go look at Now
// Playing" the way playing one is — either way the sheet closes. QUEUE plays the
// cursor's row (sonos_queue_tap_commit: seeks the selected room's own queue to that row's real
// position and plays it) and returns to HOME the same way MUSIK does, UNLESS the row is
// currently held (app_nav_queue_hold): then this drops it instead — commits
// sonos_queue_hold_commit's reorder (or nothing, if dropped back where it started), releases
// the grab, and stays on QUEUE, since a reorder is not "go look at Now Playing" the way playing
// a row is. Resets the idle clock.
sonos_intent_batch_t app_nav_tap(app_nav_state_t *s);

// Whether the browse item at `index` of the current list carries what a tap could actually
// send — keyed on what the row IS (sonos_model_list_kind_at), since a playlist (SQ: container)
// and a favorite (<item>) need different things on the wire (ctl_action_play_item sends
// uri+meta regardless of kind): a playlist is played by its own uri, already keyed by the
// container's id, so blank meta there (sonos_ctl_browse.c's warning: an entry whose r:resMD
// overflowed SONOS_META_LEN is still listed, title/uri/id parsed fine, meta left empty) does
// not refuse it; a favorite IS its resource and needs its resMD (meta) for the service
// descriptor the bare uri lacks, so blank meta there is a real refusal. False for
// index >= model.item_count too. app_nav_tap uses this to refuse rather than send a request
// that can't work and pretend it worked; the caller (app_screen_musik.c) uses the same answer
// to render that row visibly disabled, so the refusal is not only in the log.
bool app_nav_item_playable(const app_nav_state_t *s, size_t index);

// Whether the browse item at `index` could be added to the selected room's own queue: playable
// (above) and not a live stream (sonos_item_is_stream) — a radio/line-in favorite has no track
// list for AddURIToQueue to enqueue. False for the same out-of-range index as app_nav_item_
// playable. The musik choice sheet (app_musik_choice_overlay.h) uses this to decide whether it
// offers one row (play now) or two (play now / add to queue).
bool app_nav_item_queueable(const app_nav_state_t *s, size_t index);

// Now Playing's centre disc: toggle pause/resume on model.selected, exposed separately because
// HOME's generic tap is a no-op (above).
sonos_intent_batch_t app_nav_play_pause(app_nav_state_t *s);

// Now Playing's prev/next touch targets: dir > 0 is next, dir < 0 is previous, on
// model.selected's group. Empty batch when there is no selected player.
sonos_intent_batch_t app_nav_track(app_nav_state_t *s, int dir);

// Music door on Now Playing: the target screen doesn't exist yet (later rounds). Resets the
// idle clock like every nav_* call; otherwise a deliberate no-op, not a missing feature.
void app_nav_stub(app_nav_state_t *s);

// Now Playing's left door (HOME) opens MUSIK. No-op anywhere else. Resets the idle clock.
void app_nav_door_musik(app_nav_state_t *s);

// While the MUSIK choice sheet is open, this closes it — leaves without playing or queueing
// either — and nothing else; the sheet is modal, so a back here must never also fall through to
// MUSIK's own back arrow underneath it. Otherwise, the back arrow: MUSIK -> HOME (its only
// door, above), GROUP -> HOME, QUEUE -> HOME, VOLUME -> HOME. No-op on HOME or while the room
// overlay is open (it has its own dismiss, below). Resets the idle clock.
void app_nav_back(app_nav_state_t *s);

// ---- room overlay (Now Playing's room name/chevron; app_room_overlay.h) ----

// Open the overlay from HOME (cursor starts on model.selected) if it is closed, or dismiss it
// (no selection change) if it is already open — "the chevron again" per app_room_overlay.h.
// No-op off HOME while closed. Opening clears room_turned and room_ms, so the overlay starts
// on the APP_NAV_ROOM_DISMISS_MS no-input countdown until the first detent. Resets the idle
// clock.
void app_nav_room_toggle(app_nav_state_t *s);

// Dismiss the overlay without changing the selection (a tap outside the sheet). No-op while
// already closed. Resets the idle clock.
void app_nav_room_dismiss(app_nav_state_t *s);

// Commit `player_index` as model.selected and close the overlay — the knob+tap path (tap
// inside the sheet commits room_cursor) and the direct-row-tap path both call this, the
// latter with whichever row was touched regardless of where the cursor was. Out-of-range
// leaves the overlay open and commits nothing. Resets the idle clock. Selecting a room is
// local state, not a remote command, so this always returns an empty batch.
sonos_intent_batch_t app_nav_room_select(app_nav_state_t *s, size_t player_index);

// Advance the idle clock by `elapsed_ms` (call once per UI tick, e.g. every 200 ms). When the
// clock reaches APP_NAV_IDLE_MS and the surface is not already HOME, jumps to HOME and resets
// the clock. Never touches the model: the selection/cursor from before the timeout survive.
//
// While the room overlay is open, it owns its own timeout instead (APP_NAV_IDLE_MS never
// fires on it): once the dial has turned (room_turned), room_ms counts since the last detent
// and app_nav_room_select()s the cursor at APP_NAV_ROOM_COMMIT_MS, so a dial the owner is
// actively using is never silently dismissed; before any detent, room_ms counts since the
// overlay opened and app_nav_room_dismiss()es at APP_NAV_ROOM_DISMISS_MS instead. Checked
// before the overlay could ever be reached by the generic idle path.
//
// Returns which refresh(es) just came due (see app_nav_refresh_t), each independently, each
// resetting its own clock.
app_nav_refresh_t app_nav_tick(app_nav_state_t *s, uint32_t elapsed_ms);

// ---- screen-wide swipe gesture (app_screen.c's one on_gesture handler) ----

typedef enum {
    APP_NAV_SWIPE_LEFT,
    APP_NAV_SWIPE_RIGHT,
} app_nav_swipe_dir_t;

typedef enum {
    APP_NAV_GESTURE_NONE = 0,          // every other surface/direction: the handler does nothing
    APP_NAV_GESTURE_DOOR_GROUP_ROOMS,  // HOME, swipe right
    APP_NAV_GESTURE_DOOR_QUEUE,        // HOME, swipe left
    APP_NAV_GESTURE_BACK,              // GROUP swipe left, or QUEUE swipe right
} app_nav_gesture_t;

// Pure dispatch for the one screen-wide swipe handler: which existing door/back call (if any)
// a swipe in `dir` on `surface` should trigger. Group rooms and the queue are mirror-image
// doors — right/left to open, the opposite direction to leave — so this is one small table,
// not a spine. The caller still goes through app_nav_door_group_rooms/app_nav_door_queue/
// app_nav_back themselves (each keeps its own surface guard); this only decides which one, so
// the decision itself is host-testable without LVGL's lv_dir_t.
app_nav_gesture_t app_nav_gesture_action(app_surface_t surface, app_nav_swipe_dir_t dir);

// ---- Group rooms (app_screen_group_rooms.h), reached by a swipe right on Now Playing ----

// Opens APP_SURFACE_GROUP from HOME: freezes rooms_anchor at model.selected and seeds
// rooms_initial/rooms_ticked from each room's current membership (follows the anchor's
// coordinator). No-op off HOME. Resets the idle clock.
void app_nav_door_group_rooms(app_nav_state_t *s);

// Toggles `player_index`'s draft tick and moves rooms_cursor there — the direct-row-touch
// path. The anchor's own row is locked (always ticked, never leaves its own group this way)
// and an out-of-range index is a no-op. No-op off APP_SURFACE_GROUP. Resets the idle clock.
void app_nav_group_rooms_toggle_row(app_nav_state_t *s, size_t player_index);

// The knob+tap path: toggles whichever row rooms_cursor currently points at. No-op off
// APP_SURFACE_GROUP. Resets the idle clock.
void app_nav_group_rooms_toggle_cursor(app_nav_state_t *s);

// How many rooms will play together if the draft commits as-is (app_group_rooms.h): the
// anchor plus every other ticked room. Valid on APP_SURFACE_GROUP only.
size_t app_nav_group_rooms_count(const app_nav_state_t *s);

// ---- The queue (app_screen_queue.h), reached by a swipe left on Now Playing ----

// Opens APP_SURFACE_QUEUE from HOME. No-op off HOME. The caller (app_screen.c's
// request_fresh_data) browses the selected room's own Q:0 the moment it becomes current;
// model.queue_cursor is left untouched here and resolved once that data lands, by
// sonos_model_set_queue's own cursor-preservation rule — same pattern as app_nav_door_musik. A
// tap here plays the cursor's row (app_nav_tap, sonos_queue_tap_commit). Resets the idle clock.
void app_nav_door_queue(app_nav_state_t *s);

// Hold grabs the row the knob cursor is on (queue_held = true, queue_hold_origin = the window
// index it started at): "if one holds, one can move it with the dial — not the touch, as this
// will be too difficult" — dragging a row under a fingertip on a 360 px round panel is not
// aimable, so the dial does the moving instead (app_nav_knob's queue_held branch,
// sonos_queue_move_row). A second hold, before a tap drops it, is a cancel: walks the row back
// to queue_hold_origin (each step is its own inverse) and releases the grab, committing
// nothing — the safer default for a gesture that changes the owner's real queue. No-op off
// QUEUE or on an empty queue. Resets the idle clock.
void app_nav_queue_hold(app_nav_state_t *s);

// Commits the draft: for every room whose tick changed since the screen opened, calls
// sonos_join()/sonos_leave() (app_group_rooms.h decides which; sonos_model.h decides what each
// one sends, including its own leave-then-join — this never repeats that rule) and collects
// every intent into one batch for the caller to execute, in order. Always returns to HOME
// (per the design: "After applying, return to Now playing"), even when nothing changed. No-op
// (empty batch, no surface change) off APP_SURFACE_GROUP. Resets the idle clock.
app_group_apply_batch_t app_nav_group_rooms_apply(app_nav_state_t *s);

// ---- Volume (app_screen_volume.h), reached by Now Playing's Volumes door ----

// Opens APP_SURFACE_VOLUME from HOME: freezes vol_rooms/vol_room_count at model.selected's own
// group (app_volume_rooms_list) and targets model.selected's own row by default — the dial
// keeps adjusting the same room it already was on HOME, until a tap retargets it. No-op off
// HOME. Resets the idle clock.
void app_nav_door_volume(app_nav_state_t *s);

// A tap on a row: `is_group` targets the whole-group row, otherwise `room_slot` (an index into
// vol_rooms) — out-of-range when !is_group is a no-op. Local state only, no intent: picking
// which row the dial controls is not a remote command. No-op off APP_SURFACE_VOLUME. Resets
// the idle clock.
void app_nav_volume_tap_row(app_nav_state_t *s, bool is_group, size_t room_slot);

// ---- Provisioning (app_screen_provision.h), driven by provision_is_active() ----

// Called every tick (app_screen_on_tick, alongside app_nav_tick) with whatever provision_is_
// active() currently reads. `true` switches to APP_SURFACE_PROVISION from any surface it finds
// current — a splash, not a door, so nothing needs to have opened it. `false` returns to HOME,
// but only when PROVISION is actually current; otherwise a no-op, so a join that already landed
// (and the surface already moved home or wherever the owner is) is left alone. Not an input:
// does not touch the idle clock.
void app_nav_provision_sync(app_nav_state_t *s, bool provisioning_active);

// The security requirement itself, as one pure decision: the knob's own AP + setup server must
// exist only while APP_SURFACE_PROVISION is the current surface — never a moment longer, so an
// attacker never has a window where the knob is quietly serving a setup page. `station_
// associated` (a phone currently joined to the AP) is accepted here so the invariant is tested
// against it directly, not to grant it an exception: a phone mid-form buys no grace once the
// surface has moved on. The caller (app_screen.c's tick) is the one place that acts on this —
// call provision_stop() whenever it returns false and the AP is still up — rather than trusting
// every surface-leaving path to remember on its own.
bool app_nav_provision_ap_should_be_up(bool surface_is_provision, bool station_associated);

// ---- HOME's own "Set up" door (README follow-up: move networks without a computer) ----------

// Whether HOME's empty state should offer the "Set up" button that opens the provisioning
// screen: the last answer that landed held nothing (APP_LIST_EMPTY), or the cold boot's first
// sweep is still looking (APP_LIST_LOADING, !waking) — someone who already knows the knob is on
// the wrong network shouldn't have to wait out a discovery that is going to fail before they can
// do anything about it. Not offered for a post-wake refresh still outstanding (APP_LIST_LOADING,
// waking — the model is already known, see app_now_playing_empty_title()) and not a populated
// list. No second clock: an empty ANSWER offers the button the instant it lands, same tick — the
// button itself does nothing to the AP (app_nav_door_provision below is what does, and only once
// pressed).
bool app_nav_home_qr_offer(app_list_load_state_t empty_state, bool waking);

// Opens APP_SURFACE_PROVISION from HOME — a plain door, same idiom as app_nav_door_musik/
// _queue/_volume/_group_rooms above, not the splash app_nav_provision_sync's own two mandatory
// reasons use. No-op off HOME. Resets the idle clock. Local state only: the caller
// (app_screen.c's "Set up" button handler) is what actually calls provision_start() — pressing
// the button is what brings the AP up, never its mere appearance — so the screen must not draw
// its QR until provision_is_active() confirms the AP really is (see app_screen_provision.c).
void app_nav_door_provision(app_nav_state_t *s);

// One knob step: moves every room (vol_is_group) or just vol_target (app_volume_rooms_turn),
// writes the result back into model.players so the next step continues from it, and returns one
// SET_VOLUME intent per room that actually changed — never more than vol_room_count, always within
// app_volume_turn_batch_t's own SONOS_MAX_PLAYERS cap. Empty batch off APP_SURFACE_VOLUME.
// Resets the idle clock. The caller (app_screen.c) still owns the echo/grace timing per room
// (app_volume.h) — this only decides what moved and what to send.
app_volume_turn_batch_t app_nav_volume_knob(app_nav_state_t *s, int dir);
