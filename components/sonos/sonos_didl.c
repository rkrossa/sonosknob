// Reads values back out of Sonos XML. See sonos_didl.h for the contract.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sonos_didl.h"
#include "sonos_model.h"
#include "sonos_str.h"

// "H+:MM:SS": hours (one or more digits), then exactly two-digit minutes and seconds. Rejects
// anything else — notably "NOT_IMPLEMENTED", which some players return instead of 0:00:00.
bool sonos_hms_to_seconds(const char *hms, uint32_t *out_sec) {
    unsigned h, m, s;
    int consumed = 0;
    if (sscanf(hms, "%u:%2u:%2u%n", &h, &m, &s, &consumed) != 3) { return false; }
    if (hms[consumed] != '\0' || m > 59 || s > 59) { return false; }
    *out_sec = h * 3600u + m * 60u + s;
    return true;
}

void sonos_seconds_to_mss(uint32_t seconds, char *out, size_t cap) {
    snprintf(out, cap, "%u:%02u", (unsigned)(seconds / 60), (unsigned)(seconds % 60));
}

// Un-escapes one XML entity run into out[*pos..cap); advances *src past it.
// Returns false on overflow. Unknown "&...;" sequences pass through literally.
static bool unescape_one(const char **src, char *out, size_t cap, size_t *pos) {
    static const struct { const char *ent; char ch; } k_ents[] = {
        {"&amp;", '&'}, {"&lt;", '<'}, {"&gt;", '>'}, {"&quot;", '"'}, {"&apos;", '\''},
    };
    for (size_t i = 0; i < sizeof(k_ents) / sizeof(k_ents[0]); i++) {
        size_t len = strlen(k_ents[i].ent);
        if (strncmp(*src, k_ents[i].ent, len) == 0) {
            if (*pos + 1 >= cap) { return false; }
            out[(*pos)++] = k_ents[i].ch;
            *src += len;
            return true;
        }
    }
    if (*pos + 1 >= cap) { return false; }
    out[(*pos)++] = **src;
    (*src)++;
    return true;
}

// Copies [begin,end) into out, un-escaping XML entities. Returns false on overflow.
static bool unescape_span(const char *begin, const char *end, char *out, size_t cap) {
    size_t pos = 0;
    const char *p = begin;
    while (p < end) {
        if (!unescape_one(&p, out, cap, &pos)) { return false; }
    }
    out[pos] = '\0';
    return true;
}

// Finds needle (exactly len bytes) in [p, end), never reading at or past end.
static const char *find_bounded(const char *p, const char *end, const char *needle, size_t len) {
    for (; p + len <= end; p++) {
        if (strncmp(p, needle, len) == 0) { return p; }
    }
    return NULL;
}

// Finds the first "<tag" (as an exact tag name, not a prefix of a longer one) at or after
// begin, never reading at or past end, treating what follows as attributes up to '>'. Returns
// a pointer to right after that '>', or NULL if not found within [begin, end).
static const char *find_open_tag_end(const char *begin, const char *end, const char *tag) {
    size_t tag_len = strlen(tag);
    for (const char *p = memchr(begin, '<', (size_t)(end - begin)); p != NULL;
         p = memchr(p + 1, '<', (size_t)(end - (p + 1)))) {
        if (p + 1 + tag_len <= end && strncmp(p + 1, tag, tag_len) == 0) {
            char after = p[1 + tag_len];
            if (after == '>' || after == ' ' || after == '/') {
                const char *gt = memchr(p, '>', (size_t)(end - p));
                if (gt == NULL) { return NULL; }
                return gt + 1;
            }
        }
    }
    return NULL;
}

// Bounded sibling of sonos_xml_extract_tag: searches only within [begin, end), never reading
// at or past end, so a tag absent from this span can't be satisfied by one further along in
// the document (e.g. the same tag in a later DIDL-Lite entry).
bool sonos_xml_extract_tag_span(const char *begin, const char *end, const char *tag, char *out,
                                  size_t cap) {
    const char *content = find_open_tag_end(begin, end, tag);
    if (content == NULL) { return false; }

    char close[64];
    int close_n = snprintf(close, sizeof(close), "</%s>", tag);
    if (close_n < 0 || (size_t)close_n >= sizeof(close)) { return false; }
    const char *close_at = find_bounded(content, end, close, (size_t)close_n);
    if (close_at == NULL) { return false; }

    return unescape_span(content, close_at, out, cap);
}

bool sonos_xml_extract_tag(const char *xml, const char *tag, char *out, size_t cap) {
    return sonos_xml_extract_tag_span(xml, xml + strlen(xml), tag, out, cap);
}

// Values here (titles, artists) are short text; this is a bound on one found value, never on
// a whole DIDL-Lite document, so it does not grow with how rich a service's metadata gets.
#define ESCAPED_TAG_SCRATCH_LEN 256

// Copies [begin, end) into out (cap bytes, NUL-terminated, silently truncated if it would not
// fit — titles/artists are short free text, the same trade sonos_seconds_to_mss makes),
// trimming a single run of leading/trailing ASCII spaces first.
static void copy_trimmed(const char *begin, const char *end, char *out, size_t cap) {
    while (begin < end && *begin == ' ') { begin++; }
    while (end > begin && end[-1] == ' ') { end--; }
    size_t n = (size_t)(end - begin);
    if (cap == 0) { return; }
    if (n >= cap) { n = cap - 1; }
    memcpy(out, begin, n);
    out[n] = '\0';
}

void sonos_split_stream_announcement(const char *announcement, char *title, size_t title_cap,
                                      char *artist, size_t artist_cap) {
    if (artist_cap) { artist[0] = '\0'; }
    const char *end = announcement + strlen(announcement);

    // The FIRST " - " is the artist/title boundary — a title that itself contains " - " (a
    // live cut, a medley) still lands whole as the title this way; splitting on the LAST
    // occurrence instead would cut inside such a title and keep only its tail.
    const char *dash = find_bounded(announcement, end, " - ", 3);
    if (dash == NULL) {
        // Nothing confirms an artist/title shape here (even a "/" alone is not enough — it
        // could be the station's own text, not an album), so the whole string is the title and
        // the artist stays empty rather than guessed.
        copy_trimmed(announcement, end, title, title_cap);
        return;
    }

    // Only once a " - " confirms the shape do we also drop whatever precedes the first "/" —
    // the station's chosen album field, which has no line of its own to show on.
    const char *artist_begin = announcement;
    const char *slash = memchr(announcement, '/', (size_t)(dash - announcement));
    if (slash != NULL) { artist_begin = slash + 1; }

    copy_trimmed(artist_begin, dash, artist, artist_cap);
    copy_trimmed(dash + 3, end, title, title_cap);
}

bool sonos_is_transport_placeholder(const char *s) {
    size_t len = strlen(s);
    while (len && *s == ' ') { s++; len--; }
    while (len && s[len - 1] == ' ') { len--; }

    size_t lead = 0;
    while (lead < len && (s[lead] == '.' || s[lead] == '_')) { lead++; }
    size_t trail = 0;
    while (trail < len - lead && (s[len - 1 - trail] == '.' || s[len - 1 - trail] == '_')) { trail++; }

    // A border on at least one side is what marks this as transport state rather than a title —
    // a bare uppercase word (no border at all) is left alone, so a real track genuinely titled
    // "BUFFERING" still plays.
    if (lead == 0 && trail == 0) { return false; }

    size_t begin = lead, end = len - trail;
    if (end < begin + 2) { return false; }  // nothing (or one char) between the borders
    for (size_t i = begin; i < end; i++) {
        char c = s[i];
        if (!((c >= 'A' && c <= 'Z') || c == '_')) { return false; }
    }
    return true;
}

size_t sonos_didl_drop_unplayable(sonos_item_t *items, size_t count, bool is_playlists) {
    if (is_playlists) { return count; }  // a container plays off its own uri, meta or not
    // sonos_item_is_playable (sonos_model.h) is the one definition of "nothing to send" — the
    // same rule app_nav's gate reads post-ingest. is_container is stamped false here (this
    // branch is favorites only), ahead of sonos_model_set_list's own stamp, so a dropped
    // favorite never reaches the model at all.
    size_t kept = 0;
    for (size_t i = 0; i < count; i++) {
        items[i].is_container = false;
        if (!sonos_item_is_playable(&items[i])) { continue; }
        if (kept != i) { items[kept] = items[i]; }
        kept++;
    }
    return kept;
}

sonos_track_title_result_t sonos_track_title_from_meta(const char *meta_begin, const char *meta_end,
                                                         char *out, size_t cap,
                                                         char *artist, size_t artist_cap) {
    if (artist_cap) { artist[0] = '\0'; }
    char stream[ESCAPED_TAG_SCRATCH_LEN];
    bool has_stream =
        sonos_xml_extract_escaped_tag(meta_begin, meta_end, "r:streamContent", stream, sizeof(stream));
    if (has_stream && stream[0] != '\0' && !sonos_is_transport_placeholder(stream)) {
        sonos_split_stream_announcement(stream, out, cap, artist, artist_cap);
        return SONOS_TRACK_TITLE_OK;
    }

    char item_class[48];
    bool has_real_item =
        sonos_xml_extract_escaped_tag(meta_begin, meta_end, "upnp:class", item_class, sizeof(item_class)) &&
        strcmp(item_class, "object.item") != 0;
    if (has_real_item && sonos_xml_extract_escaped_tag(meta_begin, meta_end, "dc:title", out, cap)) {
        return SONOS_TRACK_TITLE_OK;
    }

    if (cap) { out[0] = '\0'; }
    return SONOS_TRACK_TITLE_NEEDS_SOURCE;
}

bool sonos_xml_extract_escaped_tag(const char *begin, const char *end, const char *tag,
                                     char *out, size_t cap) {
    char open_m[40], close_m[40];
    int on = snprintf(open_m, sizeof(open_m), "&lt;%s&gt;", tag);
    int cn = snprintf(close_m, sizeof(close_m), "&lt;/%s&gt;", tag);
    if (on < 0 || (size_t)on >= sizeof(open_m) || cn < 0 || (size_t)cn >= sizeof(close_m)) {
        return false;
    }

    const char *start = find_bounded(begin, end, open_m, (size_t)on);
    if (start == NULL) { return false; }
    const char *content = start + on;

    const char *close_at = find_bounded(content, end, close_m, (size_t)cn);
    if (close_at == NULL) { return false; }

    char once[ESCAPED_TAG_SCRATCH_LEN];
    if (!unescape_span(content, close_at, once, sizeof(once))) { return false; }
    return unescape_span(once, once + strlen(once), out, cap);
}

bool sonos_xml_extract_attr(const char *tag_start, const char *tag_end, const char *attr,
                             char *out, size_t cap) {
    char needle[32];
    int n = snprintf(needle, sizeof(needle), "%s=\"", attr);
    if (n < 0 || (size_t)n >= sizeof(needle)) { return false; }

    for (const char *p = tag_start; p + strlen(needle) <= tag_end; p++) {
        if (strncmp(p, needle, strlen(needle)) == 0) {
            const char *val = p + strlen(needle);
            const char *q = memchr(val, '"', (size_t)(tag_end - val));
            if (q == NULL) { return false; }
            return unescape_span(val, q, out, cap);
        }
    }
    return false;
}

const char *sonos_xml_find_element(const char *p, const char *tag, const char **open_end,
                                    const char **end) {
    size_t tag_len = strlen(tag);
    for (const char *s = strchr(p, '<'); s != NULL; s = strchr(s + 1, '<')) {
        if (strncmp(s + 1, tag, tag_len) != 0) { continue; }
        char after = s[1 + tag_len];
        if (after != '>' && after != ' ' && after != '/') { continue; }

        const char *gt = strchr(s, '>');
        if (gt == NULL) { return NULL; }
        if (gt[-1] == '/') {  // self-closing "<tag .../>": no separate close tag to find
            *open_end = gt;
            *end = gt + 1;
            return s;
        }

        char close[40];
        int close_n = snprintf(close, sizeof(close), "</%s>", tag);
        if (close_n < 0 || (size_t)close_n >= sizeof(close)) { return NULL; }
        const char *close_at = strstr(gt, close);
        if (close_at == NULL) { return NULL; }

        *open_end = gt;
        *end = close_at + (size_t)close_n;
        return s;
    }
    return NULL;
}

// Favorites (FV:2) come back as <item>, saved-queue playlists (SQ:) as
// <container>; both carry the same id/dc:title/res we need.
static const char *const k_entry_tags[] = {"item", "container"};

// Locates the next entry element (item or container) at or after p: whichever of the two tags
// opens first in the document. *is_container reports which of the two matched — an <item> is
// itself a resource and must carry a <res> (sonos_didl_parse enforces that); a <container> may
// be a pure folder with none, e.g. a Sonos saved-queue playlist, played by its id rather than by
// any <res> in the listing.
static const char *find_entry(const char *p, const char **open_end, const char **end,
                               bool *is_container) {
    const char *best = NULL, *best_open_end = NULL, *best_end = NULL;
    size_t best_idx = 0;
    for (size_t i = 0; i < sizeof(k_entry_tags) / sizeof(k_entry_tags[0]); i++) {
        const char *oe, *en;
        const char *s = sonos_xml_find_element(p, k_entry_tags[i], &oe, &en);
        if (s != NULL && (best == NULL || s < best)) { best = s; best_open_end = oe; best_end = en; best_idx = i; }
    }
    if (best != NULL) { *open_end = best_open_end; *end = best_end; *is_container = (best_idx == 1); }
    return best;
}

// A Sonos favorite carries the metadata the speaker actually wants in
// <r:resMD>: a whole DIDL-Lite document, escaped once inside the entry.
// Replaying the <item> wrapper instead loses the service descriptor and the
// upnp:class, and streaming and radio favorites then refuse to play. One
// unescape leaves it at the same single-escaped level as the entry fragment,
// so sonos_soap escapes it exactly once either way. Entries without an
// r:resMD (saved-queue containers) keep their own fragment.
//
// Matched directly in [start, end) — never by first copying the whole entry into a
// cap-sized buffer — because a real service's r:resMD is escaped twice (once for DIDL-Lite,
// once more to sit inside <r:resMD>) and can run well past cap while the field this function
// actually produces, unescaped once, still fits. Copying the raw entry first would fail on
// its size alone before resMD is even reached.
typedef enum {
    RES_MD_ABSENT,     // no r:resMD in this entry: caller keeps the entry's own fragment
    RES_MD_OK,          // out holds the resMD document, unescaped exactly once
    RES_MD_MALFORMED,  // r:resMD opened but never closed (reply cut off mid-entry): drop the entry
    RES_MD_TOO_BIG,     // r:resMD is well-formed but its unescaped content does not fit cap
} res_md_result_t;

static res_md_result_t extract_res_md(const char *start, const char *end, char *out, size_t cap) {
    const char *content = find_open_tag_end(start, end, "r:resMD");
    if (content == NULL) { return RES_MD_ABSENT; }

    const char *close_at = find_bounded(content, end, "</r:resMD>", strlen("</r:resMD>"));
    if (close_at == NULL) { return RES_MD_MALFORMED; }

    return unescape_span(content, close_at, out, cap) ? RES_MD_OK : RES_MD_TOO_BIG;
}

size_t sonos_didl_parse(const char *didl_xml, sonos_item_t *items, size_t cap) {
    size_t n = 0;
    const char *p = didl_xml;

    while (n < cap) {
        const char *open_end = NULL, *end = NULL;
        bool is_container = false;
        const char *start = find_entry(p, &open_end, &end, &is_container);
        if (start == NULL) { break; }
        const char *content = open_end + 1;

        // id/title/uri are read from the entry itself, never from meta, so they survive even
        // when meta can't be (RES_MD_TOO_BIG below) — a favorite with metadata too big to
        // carry still has a name and a place in the list.
        sonos_item_t *it = &items[n];
        bool has_res = sonos_xml_extract_tag_span(content, end, "res", it->uri, sizeof(it->uri));
        if (!has_res) { it->uri[0] = '\0'; }

        // A DIDL-Lite <item> is itself a resource, so a missing <res> drops the entry; a
        // <container> may legitimately have none (a folder, or a saved-queue playlist played
        // by its id) and is kept with uri left empty.
        bool ok = sonos_xml_extract_attr(start, open_end, "id", it->id, sizeof(it->id)) &&
                  sonos_xml_extract_tag_span(content, end, "dc:title", it->title, sizeof(it->title)) &&
                  (has_res || is_container);
        // dc:creator: a queue track's own artist, for its quieter second line (app_screen_queue.c).
        // Favorites/playlists carry none — left empty, same as any other field a kind doesn't use.
        if (!sonos_xml_extract_tag_span(content, end, "dc:creator", it->artist,
                                         sizeof(it->artist))) {
            it->artist[0] = '\0';
        }
        // upnp:albumArtURI: a saved-queue container can carry several (one per track it holds —
        // see extract_res_md's RES_MD_ABSENT comment below), and this takes the first, the same
        // "earliest match in the span" rule sonos_xml_extract_tag_span already applies to every
        // other single-value field here. Host-relative; sonos_art_url() resolves it against a
        // player's ip. Left empty when absent, or when it doesn't fit art_uri.
        if (!sonos_xml_extract_tag_span(content, end, "upnp:albumArtURI", it->art_uri,
                                         sizeof(it->art_uri))) {
            it->art_uri[0] = '\0';
        }
        if (ok) {
            // meta is replayed as CurrentURIMetaData, which sonos_soap escapes once more.
            // Unescaping it here would leave that round trip one level short.
            switch (extract_res_md(start, end, it->meta, sizeof(it->meta))) {
            case RES_MD_ABSENT:
                // Real saved-queue containers carry no r:resMD but several upnp:albumArtURI
                // tags, so the raw entry itself can exceed SONOS_META_LEN. Same contract as
                // RES_MD_TOO_BIG below: the entry is kept (id/title/uri intact) with meta left
                // empty, never dropped whole for a field the caller never asked for.
                if (!sonos_copy_bounded(start, (size_t)(end - start), it->meta, sizeof(it->meta))) {
                    it->meta[0] = '\0';
                }
                break;
            case RES_MD_OK:
                break;
            case RES_MD_MALFORMED:
                ok = false;
                break;
            case RES_MD_TOO_BIG:
                // Listed, not dropped: meta left empty (never a truncated fragment standing in
                // for real metadata) so the caller can see it and say so in the log — the
                // favorite just can't be played until the household's metadata shrinks or
                // SONOS_META_LEN grows.
                it->meta[0] = '\0';
                break;
            }
        }
        if (ok) { n++; }
        p = end;
    }
    return n;
}
