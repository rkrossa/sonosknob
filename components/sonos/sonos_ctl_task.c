// The worker task and its command queue: the one place that owns Sonos I/O.
// Every sonos_ctl_* entry point (sonos_ctl_upnp.c) only ever posts here and
// returns; this file is what actually blocks on sockets and HTTP. See
// sonos_ctl_priv.h and sonos_ctl.h's threading note.
#include <string.h>
#include "sonos_ctl_pending.h"
#include "sonos_ctl_priv.h"
#include "net.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

static const char *TAG = "sonos_ctl_task";

// A knob spin posts one SET_VOLUME per detent while a 2 s discovery may be in
// front of them; 8 slots dropped the tail of a fast turn, which is exactly the
// command whose value the user ends up looking at.
// Not a knob to turn when the queue fills: a producer that outruns the worker fills any depth,
// and a deeper queue only buys more seconds of the user's commands queueing behind stale
// housekeeping before the same failure. The two rules in sonos_ctl_pending.h are what bound it.
#define CMD_QUEUE_LEN 16
// Measured need: one esp_http_client call (POST or GET) plus cJSON-free XML
// parsing over the shared PSRAM buffers, no LVGL calls from this task.
// 6 KB covers esp_http_client alone per networking-under-memory-constraints;
// doubled for the SOAP response walk (sonos_xml_extract_tag recurses per
// tag, not per byte, but headroom is cheap and a silent overflow is not).
#define WORKER_STACK_BYTES (12 * 1024)
#define WORKER_PRIORITY 4  // below the LVGL port task; never contends with the UI for CPU
#define WAIT_FOR_WIFI_MS 15000
// Per command, once the link has already been up: long enough to ride out a
// roam, short enough that a dead AP costs 2 s instead of twelve HTTP timeouts.
#define LINK_WAIT_MS 2000

static QueueHandle_t s_cmd_queue;
static TaskHandle_t s_task;

static void dispatch(const ctl_cmd_t *cmd) {
    switch (cmd->kind) {
        case CTL_CMD_DISCOVER:    ctl_discover_run(); break;
        // Cleared before the I/O (like SET_VOLUME's take below) so a refresh asked for while
        // this one runs queues one entry rather than being lost. See sonos_ctl_pending.h.
        case CTL_CMD_REFRESH_PLAYER:
            ctl_state_clear_refresh(cmd->uuid);
            ctl_refresh_run(cmd->uuid);
            break;
        case CTL_CMD_BROWSE:      ctl_browse_run(cmd->list_kind, cmd->uuid, cmd->start_index); break;
        // cmd->volume is stale by the time this runs (sonos_ctl_set_volume coalesces a fast
        // turn into one queue entry per room); ctl_state_take_volume() reads the latest value.
        case CTL_CMD_SET_VOLUME:  ctl_action_set_volume(cmd->uuid, ctl_state_take_volume(cmd->uuid)); break;
        case CTL_CMD_PLAY_ITEM:   ctl_action_play_item(cmd->uuid, ctl_state_take_item()); break;
        case CTL_CMD_ADD_TO_QUEUE: ctl_action_add_to_queue(cmd->uuid, ctl_state_take_item()); break;
        case CTL_CMD_PLAY_QUEUE_ITEM:
            ctl_action_play_queue_item(cmd->uuid, cmd->track_nr); break;
        case CTL_CMD_REORDER_QUEUE_ITEM:
            ctl_action_reorder_queue_item(cmd->uuid, cmd->reorder_starting_index,
                                           cmd->reorder_insert_before, cmd->reorder_update_id);
            break;
        case CTL_CMD_PAUSE:       ctl_action_pause(cmd->uuid); break;
        case CTL_CMD_RESUME:      ctl_action_resume(cmd->uuid); break;
        case CTL_CMD_NEXT:        ctl_action_next(cmd->uuid); break;
        case CTL_CMD_PREV:        ctl_action_prev(cmd->uuid); break;
        case CTL_CMD_JOIN:        ctl_group_join(cmd->uuid, cmd->coordinator); break;
        case CTL_CMD_LEAVE:       ctl_group_leave(cmd->uuid); break;
        case CTL_CMD_DUMP_POSITION: ctl_dump_position_run(cmd->uuid); break;
        case CTL_CMD_DUMP_TOPOLOGY: ctl_dump_topology_run(); break;
    }
}

static void worker_task(void *arg) {
    (void)arg;
    if (!net_wait_connected(WAIT_FOR_WIFI_MS)) {
        ESP_LOGW(TAG, "no Wi-Fi after %d ms; starting anyway, discovery will keep failing until it joins",
                 WAIT_FOR_WIFI_MS);
    }

    bool logged_watermark = false;
    ctl_cmd_t cmd;
    for (;;) {
        if (xQueueReceive(s_cmd_queue, &cmd, portMAX_DELAY) != pdTRUE) { continue; }
        // Without this a dropped AP turns every queued command into three
        // 4 s HTTP timeouts, and the backlog outlives the outage.
        if (!net_is_connected() && !net_wait_connected(LINK_WAIT_MS)) {
            ESP_LOGW(TAG, "no Wi-Fi, dropping kind=%d", (int)cmd.kind);
            continue;
        }
        dispatch(&cmd);
        if (!logged_watermark) {
            // One line, once: the number that says whether WORKER_STACK_BYTES was a good guess.
            ESP_LOGI(TAG, "stack high-water mark after first command: %u B free",
                     (unsigned)(uxTaskGetStackHighWaterMark(NULL) * sizeof(StackType_t)));
            logged_watermark = true;
        }
    }
}

void ctl_task_start(void) {
    if (s_task) { return; }  // idempotent, matches sonos_ctl_init()'s contract
    s_cmd_queue = xQueueCreate(CMD_QUEUE_LEN, sizeof(ctl_cmd_t));
    xTaskCreate(worker_task, "sonos_ctl", WORKER_STACK_BYTES / sizeof(StackType_t), NULL,
                WORKER_PRIORITY, &s_task);
}

// Non-blocking by construction: a full queue drops the command rather than
// stalling whoever is calling from the LVGL task. Losing a rare command under
// heavy load is better than freezing the UI.
//
// Which command is lost is not left to arrival order. The last SONOS_CMD_QUEUE_RESERVE slots
// belong to the owner: housekeeping (discover/refresh/browse, all posted by a timer) stands
// aside there, so a backlog of timer work can never be the reason a turn or a tap does
// nothing. A refused refresh costs one second of staleness; a dropped tap costs the knob.
bool ctl_task_post(const ctl_cmd_t *cmd) {
    if (!s_cmd_queue) { return false; }
    if (!sonos_cmd_admit(cmd->kind, uxQueueSpacesAvailable(s_cmd_queue))) {
        // Housekeeping standing aside is the design working, not a fault: debug, not warn.
        // A user command reaching here means the queue is genuinely full with user commands.
        if (sonos_cmd_is_user_intent(cmd->kind)) {
            ESP_LOGE(TAG, "command queue full, dropping user command kind=%d", (int)cmd->kind);
        } else {
            ESP_LOGD(TAG, "queue near full, deferring housekeeping kind=%d", (int)cmd->kind);
        }
        return false;
    }
    if (xQueueSend(s_cmd_queue, cmd, 0) != pdTRUE) {
        ESP_LOGE(TAG, "command queue full, dropping kind=%d", (int)cmd->kind);
        return false;
    }
    return true;
}
