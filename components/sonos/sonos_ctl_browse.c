// ContentDirectory Browse (favorites/playlists). Household-wide data, so it
// goes to any one known player — see ctl_state_any_player_ip(). See
// sonos_ctl_priv.h.
#include <inttypes.h>
#include <string.h>
#include "sonos_ctl_priv.h"
#include "sonos_ctl_pure.h"
#include "sonos_soap.h"
#include "sonos_didl.h"
#include "esp_log.h"
#include "esp_attr.h"

static const char *TAG = "sonos_ctl_browse";

// Ask for exactly what we can hold. Asking for 100 would make a household with
// many favorites answer with a body past CTL_HTTP_BUF_LEN, which ctl_soap_send
// then rejects whole — an empty list instead of the first screenful.
#define BROWSE_REQUESTED_COUNT SONOS_MAX_ITEMS

EXT_RAM_BSS_ATTR static sonos_item_t s_items[SONOS_MAX_ITEMS];  // 25 KB: never on the stack
EXT_RAM_BSS_ATTR static char s_result_xml[CTL_HTTP_BUF_LEN];    // <Result> unescaped into here

void ctl_browse_run(sonos_list_t kind, const char *uuid, uint32_t start_index) {
    // The queue is the selected room's own (Q:0 on its own player); favorites/playlists are
    // household-wide, so any discovered player answers for those — see ctl_state_any_player_ip.
    const char *ip = (kind == SONOS_LIST_QUEUE) ? ctl_state_player_ip(uuid)
                                                 : ctl_state_any_player_ip();
    if (!ip) {
        ESP_LOGW(TAG, "browse: no player discovered yet");
        ctl_state_publish_list(kind, NULL, 0, start_index, SONOS_CTL_TOTAL_UNKNOWN, 0);
        return;
    }

    int built = sonos_soap_browse(sonos_soap_object_id(kind), start_index, BROWSE_REQUESTED_COUNT,
                                   CTL_SOAP_OUT);
    if (!ctl_soap_send(ip, built, CTL_SOAP_MAX_ATTEMPTS)) {
        ctl_state_publish_list(kind, NULL, 0, start_index, SONOS_CTL_TOTAL_UNKNOWN, 0);
        return;
    }

    long returned = ctl_soap_response_counter("NumberReturned");
    long total = ctl_soap_response_counter("TotalMatches");
    uint32_t total_matches = total >= 0 ? (uint32_t)total : SONOS_CTL_TOTAL_UNKNOWN;
    // The queue's own UpdateID, read off this same Browse response — ReorderTracksInQueue
    // refuses a stale one, so this is the one place it is captured, alongside the window it
    // describes (sonos_model_t.queue_update_id, set by app_screen.c from this call's output).
    long update_id = ctl_soap_response_counter("UpdateID");

    if (!sonos_xml_extract_tag(g_ctl_http_buf, "Result", s_result_xml, sizeof(s_result_xml))) {
        ESP_LOGW(TAG, "browse: no <Result> in response, or it did not fit %u B",
                 (unsigned)sizeof(s_result_xml));
        ctl_state_publish_list(kind, NULL, 0, start_index, SONOS_CTL_TOTAL_UNKNOWN, 0);
        return;
    }

    size_t n = sonos_didl_parse(s_result_xml, s_items, SONOS_MAX_ITEMS);
    ESP_LOGI(TAG, "browse: start=%" PRIu32 " %u item(s) parsed (NumberReturned=%ld TotalMatches=%ld)",
             start_index, (unsigned)n, returned, total);
    // Every shortfall is named, not silently rendered as a complete list.
    if (returned >= 0 && (size_t)returned != n) {
        ESP_LOGW(TAG, "browse: %ld entries returned but %u parsed — an entry overflowed a field",
                 returned, (unsigned)n);
        ESP_LOGW(TAG, "browse: raw result head: %.400s", s_result_xml);
    }
    // meta[0] == '\0' with the entry otherwise parsed means its r:resMD (or, for a playlist
    // container with none, its own raw fragment) was too big for SONOS_META_LEN
    // (sonos_didl_parse). For a favorite that is a real refusal: it has no uri of its own to
    // fall back on, so there is nothing to send — the owner's rule is to drop it rather than
    // list a row that only refuses. For a playlist (container) it is routine and harmless — it
    // plays off its own uri regardless of meta (sonos_ctl_action.c loads it into the room's
    // queue), so sonos_didl_drop_unplayable leaves playlists untouched.
    bool is_playlists = (kind == SONOS_LIST_PLAYLISTS);
    for (size_t i = 0; i < n; i++) {
        if (s_items[i].meta[0] == '\0' && !is_playlists) {
            ESP_LOGW(TAG, "browse: favorite %s (%s) has metadata too large for %d-byte meta; "
                     "dropping it from the list", s_items[i].id, s_items[i].title, SONOS_META_LEN);
        }
    }
    n = sonos_didl_drop_unplayable(s_items, n, is_playlists);
    if (total > (long)(start_index + n)) {
        ESP_LOGI(TAG, "browse: window [%" PRIu32 ", %" PRIu32 ") of %ld — more to page",
                 start_index, (uint32_t)(start_index + n), total);
    }
    ctl_state_publish_list(kind, s_items, n, start_index, total_matches,
                            update_id >= 0 ? (uint32_t)update_id : 0);
}
