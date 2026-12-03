#include <stdio.h>
#include <string.h>
#include "sonos_art.h"
#include "sonos_str.h"

static bool is_absolute(const char *uri) {
    return strncmp(uri, "http://", 7) == 0 || strncmp(uri, "https://", 8) == 0;
}

bool sonos_art_url(const char *art_uri, const char *player_ip, char *out, size_t cap) {
    if (art_uri[0] == '\0' || player_ip[0] == '\0') { return false; }

    if (is_absolute(art_uri)) {
        return sonos_copy_bounded(art_uri, strlen(art_uri), out, cap);
    }

    char built[SONOS_ART_URL_LEN];
    int n = snprintf(built, sizeof(built), "http://%s:1400%s", player_ip, art_uri);
    if (n < 0 || (size_t)n >= sizeof(built)) { return false; }
    return sonos_copy_bounded(built, (size_t)n, out, cap);
}
