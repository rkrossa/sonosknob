// Host unit tests for reading Sonos XML back (components/sonos/sonos_didl.c).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "unity.h"
#include "sonos_didl.h"

void setUp(void) {}
void tearDown(void) {}

// ── sonos_xml_extract_tag ────────────────────────────────────────────────
void test_extract_tag_simple(void) {
    char out[64];
    bool ok = sonos_xml_extract_tag("<a><Status>OK</Status></a>", "Status", out, sizeof(out));
    TEST_ASSERT_TRUE(ok);
    TEST_ASSERT_EQUAL_STRING("OK", out);
}

void test_extract_tag_unescapes_entities(void) {
    char out[64];
    bool ok = sonos_xml_extract_tag("<Title>Tom &amp; Jerry&apos;s &quot;Show&quot; &lt;live&gt;</Title>",
                                     "Title", out, sizeof(out));
    TEST_ASSERT_TRUE(ok);
    TEST_ASSERT_EQUAL_STRING("Tom & Jerry's \"Show\" <live>", out);
}

void test_extract_tag_with_attributes_on_open_tag(void) {
    char out[64];
    bool ok = sonos_xml_extract_tag("<res protocolInfo=\"x\">http://a/b.mp3</res>", "res", out, sizeof(out));
    TEST_ASSERT_TRUE(ok);
    TEST_ASSERT_EQUAL_STRING("http://a/b.mp3", out);
}

void test_extract_tag_missing(void) {
    char out[64];
    TEST_ASSERT_FALSE(sonos_xml_extract_tag("<a><Status>OK</Status></a>", "Volume", out, sizeof(out)));
}

void test_extract_tag_too_small_buffer(void) {
    char out[4];
    TEST_ASSERT_FALSE(sonos_xml_extract_tag("<Status>OK-but-long</Status>", "Status", out, sizeof(out)));
}

// ── sonos_didl_parse ──────────────────────────────────────────────────────
static const char *k_didl_two_items =
    "<DIDL-Lite xmlns=\"urn:schemas-upnp-org:metadata-1-0/DIDL-Lite/\">"
    "<item id=\"FV:2/13\" parentID=\"FV:2\" restricted=\"1\">"
    "<dc:title>My Favorite</dc:title>"
    "<res protocolInfo=\"sonos.com-spotify\">x-sonos-spotify:track1</res>"
    "<upnp:class>object.item</upnp:class>"
    "</item>"
    "<item id=\"FV:2/14\" parentID=\"FV:2\" restricted=\"1\">"
    "<dc:title>Second One</dc:title>"
    "<res protocolInfo=\"sonos.com-spotify\">x-sonos-spotify:track2</res>"
    "</item>"
    "</DIDL-Lite>";

void test_didl_parse_two_items(void) {
    sonos_item_t items[4];
    size_t n = sonos_didl_parse(k_didl_two_items, items, 4);
    TEST_ASSERT_EQUAL_UINT(2, n);

    TEST_ASSERT_EQUAL_STRING("FV:2/13", items[0].id);
    TEST_ASSERT_EQUAL_STRING("My Favorite", items[0].title);
    TEST_ASSERT_EQUAL_STRING("x-sonos-spotify:track1", items[0].uri);
    TEST_ASSERT_NOT_NULL(strstr(items[0].meta, "<item id=\"FV:2/13\""));
    TEST_ASSERT_NOT_NULL(strstr(items[0].meta, "</item>"));

    TEST_ASSERT_EQUAL_STRING("FV:2/14", items[1].id);
    TEST_ASSERT_EQUAL_STRING("Second One", items[1].title);
    TEST_ASSERT_EQUAL_STRING("x-sonos-spotify:track2", items[1].uri);
}

// A queue track carries its own dc:creator — the quieter second line app_screen_queue.c shows.
void test_didl_parse_reads_queue_track_artist(void) {
    const char *xml =
        "<DIDL-Lite><item id=\"Q:0/1\" parentID=\"Q:0\" restricted=\"1\">"
        "<dc:title>Nightswimming</dc:title><dc:creator>R.E.M.</dc:creator>"
        "<res>x-file-cifs:track1</res></item></DIDL-Lite>";
    sonos_item_t items[1];
    TEST_ASSERT_EQUAL_UINT(1, sonos_didl_parse(xml, items, 1));
    TEST_ASSERT_EQUAL_STRING("R.E.M.", items[0].artist);
}

// Favorites/playlists carry no dc:creator — left empty, not whatever the previous slot held.
void test_didl_parse_leaves_artist_empty_when_absent(void) {
    sonos_item_t items[2];
    memset(items, 'x', sizeof(items));
    size_t n = sonos_didl_parse(k_didl_two_items, items, 2);
    TEST_ASSERT_EQUAL_UINT(2, n);
    TEST_ASSERT_EQUAL_STRING("", items[0].artist);
    TEST_ASSERT_EQUAL_STRING("", items[1].artist);
}

// k_didl_two_items carries no upnp:albumArtURI at all — left empty, not whatever the previous
// slot held, same contract as artist above.
void test_didl_parse_leaves_art_uri_empty_when_absent(void) {
    sonos_item_t items[2];
    memset(items, 'x', sizeof(items));
    size_t n = sonos_didl_parse(k_didl_two_items, items, 2);
    TEST_ASSERT_EQUAL_UINT(2, n);
    TEST_ASSERT_EQUAL_STRING("", items[0].art_uri);
    TEST_ASSERT_EQUAL_STRING("", items[1].art_uri);
}

// An entry whose upnp:albumArtURI does not fit SONOS_ART_URI_LEN is kept — id/title/uri
// untouched — with art_uri left empty, never a truncated path that would fetch the wrong file.
void test_didl_parse_oversized_art_uri_dropped_cleanly(void) {
    char art[SONOS_ART_URI_LEN + 64];
    memset(art, 'a', sizeof(art) - 1);
    art[sizeof(art) - 1] = '\0';

    char xml[sizeof(art) + 256];
    snprintf(xml, sizeof(xml),
             "<item id=\"FV:2/1\"><dc:title>T</dc:title><res>u</res>"
             "<upnp:albumArtURI>/getaa?u=%s</upnp:albumArtURI></item>",
             art);
    sonos_item_t items[2];
    TEST_ASSERT_EQUAL_UINT(1, sonos_didl_parse(xml, items, 2));
    TEST_ASSERT_EQUAL_STRING("FV:2/1", items[0].id);
    TEST_ASSERT_EQUAL_STRING("T", items[0].title);
    TEST_ASSERT_EQUAL_STRING("u", items[0].uri);
    TEST_ASSERT_EQUAL_STRING("", items[0].art_uri);
}

void test_didl_parse_stops_at_capacity(void) {
    sonos_item_t items[1];
    size_t n = sonos_didl_parse(k_didl_two_items, items, 1);
    TEST_ASSERT_EQUAL_UINT(1, n);
    TEST_ASSERT_EQUAL_STRING("FV:2/13", items[0].id);
}

void test_didl_parse_empty_result(void) {
    sonos_item_t items[4];
    size_t n = sonos_didl_parse("<DIDL-Lite xmlns=\"urn:schemas-upnp-org:metadata-1-0/DIDL-Lite/\"></DIDL-Lite>",
                                 items, 4);
    TEST_ASSERT_EQUAL_UINT(0, n);
}

void test_didl_parse_malformed_no_items(void) {
    sonos_item_t items[4];
    size_t n = sonos_didl_parse("not even xml", items, 4);
    TEST_ASSERT_EQUAL_UINT(0, n);
}

void test_didl_parse_skips_item_missing_id(void) {
    const char *xml =
        "<item parentID=\"FV:2\"><dc:title>No Id</dc:title><res>uri1</res></item>"
        "<item id=\"FV:2/15\"><dc:title>Has Id</dc:title><res>uri2</res></item>";
    sonos_item_t items[4];
    size_t n = sonos_didl_parse(xml, items, 4);
    TEST_ASSERT_EQUAL_UINT(1, n);
    TEST_ASSERT_EQUAL_STRING("FV:2/15", items[0].id);
}

// meta is replayed as CurrentURIMetaData, which the SOAP builder escapes once.
// Unescaping it here too would send Sonos a bare '&' and break the XML.
void test_didl_parse_meta_keeps_entities_escaped(void) {
    const char *xml =
        "<item id=\"FV:2/13\"><dc:title>Tom &amp; Jerry</dc:title>"
        "<res>x-sonos:a&amp;b</res></item>";
    sonos_item_t items[2];
    TEST_ASSERT_EQUAL_UINT(1, sonos_didl_parse(xml, items, 2));
    TEST_ASSERT_EQUAL_STRING("Tom & Jerry", items[0].title);
    TEST_ASSERT_EQUAL_STRING("x-sonos:a&b", items[0].uri);
    TEST_ASSERT_NOT_NULL(strstr(items[0].meta, "<dc:title>Tom &amp; Jerry</dc:title>"));
    TEST_ASSERT_NULL(strstr(items[0].meta, "<dc:title>Tom & Jerry"));
}

// A real favorite wraps the metadata the speaker needs in <r:resMD>, escaped
// once inside the entry. Replaying the <item> wrapper instead drops the
// service descriptor and the upnp:class, and the favorite refuses to play.
void test_didl_parse_favorite_meta_comes_from_res_md(void) {
    const char *xml =
        "<item id=\"FV:2/17\" parentID=\"FV:2\">"
        "<dc:title>Radio 4</dc:title>"
        "<res protocolInfo=\"x-rincon-mp3radio:*:*:*\">x-sonosapi-stream:s12345?sid=254</res>"
        "<r:resMD>&lt;DIDL-Lite&gt;&lt;item id=\"R:0/0/1\"&gt;"
        "&lt;dc:title&gt;Radio 4&lt;/dc:title&gt;"
        "&lt;upnp:class&gt;object.item.audioItem.audioBroadcast&lt;/upnp:class&gt;"
        "&lt;desc id=\"cdudn\"&gt;SA_RINCON65031_&lt;/desc&gt;"
        "&lt;/item&gt;&lt;/DIDL-Lite&gt;</r:resMD>"
        "</item>";
    sonos_item_t items[2];
    TEST_ASSERT_EQUAL_UINT(1, sonos_didl_parse(xml, items, 2));

    // id/title/uri still come from the entry, not from the resMD document.
    TEST_ASSERT_EQUAL_STRING("FV:2/17", items[0].id);
    TEST_ASSERT_EQUAL_STRING("Radio 4", items[0].title);
    TEST_ASSERT_EQUAL_STRING("x-sonosapi-stream:s12345?sid=254", items[0].uri);

    // meta is the resMD document, unescaped exactly one level — the SOAP
    // builder puts that level back.
    TEST_ASSERT_EQUAL_STRING(
        "<DIDL-Lite><item id=\"R:0/0/1\"><dc:title>Radio 4</dc:title>"
        "<upnp:class>object.item.audioItem.audioBroadcast</upnp:class>"
        "<desc id=\"cdudn\">SA_RINCON65031_</desc></item></DIDL-Lite>",
        items[0].meta);
    TEST_ASSERT_NULL(strstr(items[0].meta, "FV:2/17"));
    TEST_ASSERT_NULL(strstr(items[0].meta, "r:resMD"));
}

// An entry that opens an r:resMD and never closes it — a Browse reply cut off
// mid-entry — is dropped, never kept with the <item> wrapper silently standing
// in for the metadata. The entry after it is still parsed.
void test_didl_parse_skips_favorite_with_unterminated_res_md(void) {
    const char *xml =
        "<item id=\"FV:2/1\"><dc:title>T</dc:title><res>u</res>"
        "<r:resMD>&lt;DIDL-Lite&gt;&lt;item/&gt;</item>"
        "<item id=\"FV:2/2\"><dc:title>Fits</dc:title><res>u2</res></item>";
    sonos_item_t items[4];
    TEST_ASSERT_EQUAL_UINT(1, sonos_didl_parse(xml, items, 4));
    TEST_ASSERT_EQUAL_STRING("FV:2/2", items[0].id);
}

// A real Spotify favorite's r:resMD is doubly-escaped and, once past SONOS_META_LEN, used to
// take the whole entry down with it (sonos_copy_bounded of [start,end) failed before resMD was
// even reached). The favorite must still list — id/title/uri come from the entry itself, not
// from resMD — with meta left empty (never a truncated fragment standing in for real metadata)
// so the caller can tell play isn't possible and say so in the log, instead of the entry
// silently vanishing from the household's Favorites.
void test_didl_parse_favorite_with_oversized_res_md_still_lists(void) {
    char res_md_escaped[SONOS_META_LEN * 2];
    memset(res_md_escaped, 'x', sizeof(res_md_escaped) - 1);
    res_md_escaped[sizeof(res_md_escaped) - 1] = '\0';

    char xml[SONOS_META_LEN * 3];
    int used = snprintf(xml, sizeof(xml),
        "<item id=\"FV:2/99\" parentID=\"FV:2\">"
        "<dc:title>Oversized Spotify Favorite</dc:title>"
        "<res protocolInfo=\"sonos.com-spotify\">x-sonos-spotify:track99</res>"
        "<r:resMD>&lt;DIDL-Lite&gt;&lt;item&gt;%s&lt;/item&gt;&lt;/DIDL-Lite&gt;</r:resMD>"
        "</item>"
        "<item id=\"FV:2/100\"><dc:title>Next One</dc:title><res>u100</res></item>",
        res_md_escaped);
    TEST_ASSERT_TRUE(used > 0 && (size_t)used < sizeof(xml));

    sonos_item_t items[4];
    size_t n = sonos_didl_parse(xml, items, 4);
    TEST_ASSERT_EQUAL_UINT(2, n);

    TEST_ASSERT_EQUAL_STRING("FV:2/99", items[0].id);
    TEST_ASSERT_EQUAL_STRING("Oversized Spotify Favorite", items[0].title);
    TEST_ASSERT_EQUAL_STRING("x-sonos-spotify:track99", items[0].uri);
    TEST_ASSERT_EQUAL_STRING("", items[0].meta);

    TEST_ASSERT_EQUAL_STRING("FV:2/100", items[1].id);
    TEST_ASSERT_EQUAL_STRING("Next One", items[1].title);
}

// ── sonos_didl_drop_unplayable ───────────────────────────────────────────
// The owner's own rule for a favorite the knob cannot reach (e.g. the real "Skyline" favorite,
// whose r:resMD overflowed SONOS_META_LEN): drop it, don't show a row that only refuses.
void test_drop_unplayable_removes_favorite_with_empty_meta(void) {
    sonos_item_t items[3] = {
        { .id = "FV:2/1", .meta = "" },
        { .id = "FV:2/2", .meta = "<DIDL-Lite/>" },
        { .id = "FV:2/3", .meta = "" },
    };
    size_t n = sonos_didl_drop_unplayable(items, 3, false);
    TEST_ASSERT_EQUAL_UINT(1, n);
    TEST_ASSERT_EQUAL_STRING("FV:2/2", items[0].id);
}

// A playlist (container) plays off its own uri regardless of meta, so empty meta there is
// routine, never a reason to drop it — is_playlists=true keeps the whole batch untouched.
void test_drop_unplayable_keeps_playlists_with_empty_meta(void) {
    sonos_item_t items[2] = {
        { .id = "SQ:1", .meta = "" },
        { .id = "SQ:2", .meta = "" },
    };
    size_t n = sonos_didl_drop_unplayable(items, 2, true);
    TEST_ASSERT_EQUAL_UINT(2, n);
}

// Order of the surviving entries must be preserved, not just their count.
void test_drop_unplayable_preserves_order_of_survivors(void) {
    sonos_item_t items[4] = {
        { .id = "FV:2/1", .meta = "a" },
        { .id = "FV:2/2", .meta = "" },
        { .id = "FV:2/3", .meta = "b" },
        { .id = "FV:2/4", .meta = "" },
    };
    size_t n = sonos_didl_drop_unplayable(items, 4, false);
    TEST_ASSERT_EQUAL_UINT(2, n);
    TEST_ASSERT_EQUAL_STRING("FV:2/1", items[0].id);
    TEST_ASSERT_EQUAL_STRING("FV:2/3", items[1].id);
}

void test_drop_unplayable_empty_list(void) {
    TEST_ASSERT_EQUAL_UINT(0, sonos_didl_drop_unplayable(NULL, 0, false));
}

// Browsing SQ: returns saved queues as <container>, not <item>.
void test_didl_parse_container_entries(void) {
    const char *xml =
        "<DIDL-Lite xmlns=\"urn:schemas-upnp-org:metadata-1-0/DIDL-Lite/\">"
        "<container id=\"SQ:12\" parentID=\"SQ:\" restricted=\"true\">"
        "<dc:title>Road Trip</dc:title>"
        "<res protocolInfo=\"x-rincon-playlist:*:*:*\">x-rincon-playlist:RINCON_1#SQ:12</res>"
        "<upnp:class>object.container.playlistContainer</upnp:class>"
        "</container></DIDL-Lite>";
    sonos_item_t items[2];
    TEST_ASSERT_EQUAL_UINT(1, sonos_didl_parse(xml, items, 2));
    TEST_ASSERT_EQUAL_STRING("SQ:12", items[0].id);
    TEST_ASSERT_EQUAL_STRING("Road Trip", items[0].title);
    TEST_ASSERT_EQUAL_STRING("x-rincon-playlist:RINCON_1#SQ:12", items[0].uri);
    TEST_ASSERT_NOT_NULL(strstr(items[0].meta, "</container>"));
}

// UNVERIFIED against any real captured payload: a captured household's five SQ: containers (see
// test_didl_parse_real_saved_queue_container below) all DO carry a <res>. This fixture only
// exercises the general DIDL-Lite allowance that a <container> (unlike an <item>) may be a pure
// folder with no <res> — kept defensively (sonos_didl_parse must not require one), not because
// Sonos saved queues are known to omit it.
void test_didl_parse_saved_queue_containers_without_res(void) {
    const char *xml =
        "<DIDL-Lite xmlns=\"urn:schemas-upnp-org:metadata-1-0/DIDL-Lite/\">"
        "<container id=\"SQ:0\" parentID=\"SQ:\" restricted=\"true\" childCount=\"12\">"
        "<dc:title>50s/60s/70s music</dc:title>"
        "<upnp:class>object.container.playlistContainer</upnp:class>"
        "<desc id=\"cdudn\" nameSpace=\"urn:schemas-rinconnetworks-com:metadata-1-0/\">RINCON_AssociatedZPUDN</desc>"
        "</container>"
        "<container id=\"SQ:1\" parentID=\"SQ:\" restricted=\"true\" childCount=\"8\">"
        "<dc:title>Road Trip</dc:title>"
        "<upnp:class>object.container.playlistContainer</upnp:class>"
        "<desc id=\"cdudn\" nameSpace=\"urn:schemas-rinconnetworks-com:metadata-1-0/\">RINCON_AssociatedZPUDN</desc>"
        "</container>"
        "<container id=\"SQ:2\" parentID=\"SQ:\" restricted=\"true\" childCount=\"3\">"
        "<dc:title>Dinner</dc:title>"
        "<upnp:class>object.container.playlistContainer</upnp:class>"
        "<desc id=\"cdudn\" nameSpace=\"urn:schemas-rinconnetworks-com:metadata-1-0/\">RINCON_AssociatedZPUDN</desc>"
        "</container>"
        "<container id=\"SQ:3\" parentID=\"SQ:\" restricted=\"true\" childCount=\"20\">"
        "<dc:title>Workout</dc:title>"
        "<upnp:class>object.container.playlistContainer</upnp:class>"
        "<desc id=\"cdudn\" nameSpace=\"urn:schemas-rinconnetworks-com:metadata-1-0/\">RINCON_AssociatedZPUDN</desc>"
        "</container>"
        "<container id=\"SQ:4\" parentID=\"SQ:\" restricted=\"true\" childCount=\"5\">"
        "<dc:title>Chill</dc:title>"
        "<upnp:class>object.container.playlistContainer</upnp:class>"
        "<desc id=\"cdudn\" nameSpace=\"urn:schemas-rinconnetworks-com:metadata-1-0/\">RINCON_AssociatedZPUDN</desc>"
        "</container>"
        "</DIDL-Lite>";
    sonos_item_t items[8];
    size_t n = sonos_didl_parse(xml, items, 8);
    TEST_ASSERT_EQUAL_UINT(5, n);

    TEST_ASSERT_EQUAL_STRING("SQ:0", items[0].id);
    TEST_ASSERT_EQUAL_STRING("50s/60s/70s music", items[0].title);
    TEST_ASSERT_EQUAL_STRING("", items[0].uri);

    TEST_ASSERT_EQUAL_STRING("SQ:4", items[4].id);
    TEST_ASSERT_EQUAL_STRING("Chill", items[4].title);
    TEST_ASSERT_EQUAL_STRING("", items[4].uri);
}

// Captured verbatim from a real household's Browse of SQ: (device log, sonos_ctl_browse.c's raw
// result head dump). The container DOES carry a <res> (file:// pointing at savedqueues.rsq#6),
// but no <r:resMD> — real saved-queue containers carry several <upnp:albumArtURI> instead, each
// one a %-escaped file path, and the whole entry runs to 1231 bytes: past SONOS_META_LEN (768),
// so the RES_MD_ABSENT fallback's raw-entry copy into meta overflows. The entry must still be
// kept (id/title/uri intact, meta merely left empty), the same way RES_MD_TOO_BIG already keeps
// an oversized favorite instead of dropping it whole.
static const char *k_real_saved_queue_container =
    "<DIDL-Lite xmlns:dc=\"http://purl.org/dc/elements/1.1/\" "
    "xmlns:upnp=\"urn:schemas-upnp-org:metadata-1-0/upnp/\" "
    "xmlns:r=\"urn:schemas-rinconnetworks-com:metadata-1-0/\" "
    "xmlns=\"urn:schemas-upnp-org:metadata-1-0/DIDL-Lite/\">"
    "<container id=\"SQ:6\" parentID=\"SQ:\" restricted=\"true\">"
    "<dc:title>Afternoon</dc:title>"
    "<res protocolInfo=\"file:*:audio/mpegurl:*\">file:///jffs/settings/savedqueues.rsq#6</res>"
    "<upnp:class>object.container.playlistContainer</upnp:class>"
    "<upnp:albumArtURI>/getaa?u=x-file-cifs%3a%2f%2fArchiveNasX7Pro%2fPublic%2fShared%2520Music"
    "%2fMusic%2fMusic%2fOliver%2520Harper%2fNeon%2520Drive%2520-%2520Past%2520Evening%2520Noon"
    "%2520Daylight%2520-%2520Single%2f02%2520Neon%2520Drive%2520(Club%2520Mix).m4a&amp;v=1199"
    "</upnp:albumArtURI>"
    "<upnp:albumArtURI>/getaa?u=x-file-cifs%3a%2f%2fArchiveNasX7Pro%2fPublic%2fShared%2520Music"
    "%2fMusic%2fMusic%2fNight%2520Harbor%2fWhat%2520Is%2520Gone_%2520(Deluxe)%2f01%2520Overtone"
    "%2520(feat.%2520Nora%2520Bennett).m4a&amp;v=1199"
    "</upnp:albumArtURI>"
    "<upnp:albumArtURI>/getaa?u=x-file-cifs%3a%2f%2fArchiveNasX7Pro%2fPublic%2fShared%2520Music"
    "%2fMusic%2fMusic%2fDerek%2520Palmer%2fLow%2520Horizon%2f04%2520Nowhere%2520Left"
    "%2520Me.m4a&amp;v=1199"
    "</upnp:albumArtURI>"
    "<upnp:albumArtURI>/getaa?u=x-file-cifs%3a%2f%2fArchiveNasX7Pro%2fPublic%2fShared%2520Music"
    "%2fMusic%2fMusic%2fDrifter%2fGold%2520Rain_%2520The%2520Golden%2520Rock%2f04%2520Winter"
    "%2520Onto%2520A%2520Shadow.mp3&amp;v=1199"
    "</upnp:albumArtURI>"
    "</container></DIDL-Lite>";

// Four <upnp:albumArtURI> tags sit in this one container (see the comment on the fixture
// above). The entry gets the FIRST one — the same "earliest tag in the span wins" rule
// sonos_xml_extract_tag_span already applies to dc:title and every other single-value field —
// not some notion of "the container's own cover", which Sonos's wire format has no field for.
void test_didl_parse_real_saved_queue_container(void) {
    sonos_item_t items[2];
    TEST_ASSERT_EQUAL_UINT(1, sonos_didl_parse(k_real_saved_queue_container, items, 2));
    TEST_ASSERT_EQUAL_STRING("SQ:6", items[0].id);
    TEST_ASSERT_EQUAL_STRING("Afternoon", items[0].title);
    TEST_ASSERT_EQUAL_STRING("file:///jffs/settings/savedqueues.rsq#6", items[0].uri);
    TEST_ASSERT_EQUAL_STRING("", items[0].meta);
    TEST_ASSERT_EQUAL_STRING(
        "/getaa?u=x-file-cifs%3a%2f%2fArchiveNasX7Pro%2fPublic%2fShared%2520Music%2fMusic%2fMusic"
        "%2fOliver%2520Harper%2fNeon%2520Drive%2520-%2520Past%2520Evening%2520Noon%2520Daylight"
        "%2520-%2520Single%2f02%2520Neon%2520Drive%2520(Club%2520Mix).m4a&v=1199",
        items[0].art_uri);
}

// Captured verbatim from a real household's queue Browse (device log, sonos_ctl_browse.c's raw
// result dump): Q:0/7 and Q:0/8 back to back. NumberReturned=24 but only 22 parsed that call —
// Q:0/8's own dc:title, "03 Gold (Na Na Nah) [Vance Riley Video Edit].m4a", is exactly 48 bytes,
// needing 49 with the NUL; SONOS_TITLE_LEN was 48, one byte short, so the entry's dc:title
// extraction failed and sonos_didl_parse dropped the whole entry — not a malformed entry, just a
// buffer sized for favorites' short names, too small for a real NAS library path's filename.
static const char *k_real_queue_long_title_entries =
    "<DIDL-Lite xmlns:dc=\"http://purl.org/dc/elements/1.1/\" "
    "xmlns:upnp=\"urn:schemas-upnp-org:metadata-1-0/upnp/\" "
    "xmlns:r=\"urn:schemas-rinconnetworks-com:metadata-1-0/\" "
    "xmlns=\"urn:schemas-upnp-org:metadata-1-0/DIDL-Lite/\">"
    "<item id=\"Q:0/7\" parentID=\"Q:0\" restricted=\"true\">"
    "<res protocolInfo=\"x-file-cifs:*:application/octet-stream:*\">"
    "x-file-cifs://ArchiveNasX7Pro/Public/Shared%20Music/Music/Music/Compilations/"
    "Summit%20Of%20Encore%202022%20Singer%20Glenn%20Fitzgerald%20-%20EP/02%20Shiver%20Rise.m4a"
    "</res>"
    "<upnp:albumArtURI>/getaa?u=x-file-cifs%3a%2f%2fArchiveNasX7Pro%2fPublic%2fShared%2520Music"
    "%2fMusic%2fMusic%2fCompilations%2fSummit%2520Of%2520Encore%25202022%2520Singer%2520Glenn"
    "%2520Fitzgerald%2520-%2520EP%2f02%2520Shiver%2520Rise.m4a&amp;v=1199</upnp:albumArtURI>"
    "<dc:title>02 Shiver Rise.m4a</dc:title>"
    "<upnp:class>object.item</upnp:class>"
    "</item>"
    "<item id=\"Q:0/8\" parentID=\"Q:0\" restricted=\"true\">"
    "<res protocolInfo=\"x-file-cifs:*:application/octet-stream:*\">"
    "x-file-cifs://ArchiveNasX7Pro/Public/Shared%20Music/Music/Music/Nova%20Beat/"
    "Gold%20(Na%20Na%20Nah)/03%20Gold%20(Na%20Na%20Nah)%20%5bVance%20Riley%20Video%20Edit%5d.m4a"
    "</res>"
    "<upnp:albumArtURI>/getaa?u=x-file-cifs%3a%2f%2fArchiveNasX7Pro%2fPublic%2fShared%2520Music"
    "%2fMusic%2fMusic%2fNova%2520Beat%2fGold%2520(Na%2520Na%2520Nah)%2f03%2520Gold%2520(Na%2520Na"
    "%2520Nah)%2520%255bVance%2520Riley%2520Video%2520Edit%255d.m4a&amp;v=1199</upnp:albumArtURI>"
    "<dc:title>03 Gold (Na Na Nah) [Vance Riley Video Edit].m4a</dc:title>"
    "<upnp:class>object.item</upnp:class>"
    "</item>"
    "</DIDL-Lite>";

void test_didl_parse_real_queue_long_title_entry_still_lists(void) {
    sonos_item_t items[2];
    size_t n = sonos_didl_parse(k_real_queue_long_title_entries, items, 2);
    TEST_ASSERT_EQUAL_UINT(2, n);

    TEST_ASSERT_EQUAL_STRING("Q:0/7", items[0].id);
    TEST_ASSERT_EQUAL_STRING("02 Shiver Rise.m4a", items[0].title);

    TEST_ASSERT_EQUAL_STRING("Q:0/8", items[1].id);
    TEST_ASSERT_EQUAL_STRING("03 Gold (Na Na Nah) [Vance Riley Video Edit].m4a", items[1].title);
    TEST_ASSERT_NOT_EQUAL(0, strlen(items[1].uri));

    TEST_ASSERT_EQUAL_STRING(
        "/getaa?u=x-file-cifs%3a%2f%2fArchiveNasX7Pro%2fPublic%2fShared%2520Music%2fMusic%2fMusic"
        "%2fCompilations%2fSummit%2520Of%2520Encore%25202022%2520Singer%2520Glenn%2520Fitzgerald"
        "%2520-%2520EP%2f02%2520Shiver%2520Rise.m4a&v=1199",
        items[0].art_uri);
    TEST_ASSERT_EQUAL_STRING(
        "/getaa?u=x-file-cifs%3a%2f%2fArchiveNasX7Pro%2fPublic%2fShared%2520Music%2fMusic%2fMusic"
        "%2fNova%2520Beat%2fGold%2520(Na%2520Na%2520Nah)%2f03%2520Gold%2520(Na%2520Na%2520Nah)"
        "%2520%255bVance%2520Riley%2520Video%2520Edit%255d.m4a&v=1199",
        items[1].art_uri);
}

// Writes one <item> fragment of exactly frag_len bytes, padding a field that
// nothing extracts so only the meta bound decides the outcome.
static size_t make_entry(char *xml, size_t cap, size_t frag_len) {
    const char *head = "<item id=\"FV:2/1\"><dc:title>T</dc:title><res>u</res><upnp:class>";
    const char *tail = "</upnp:class></item>";
    size_t pad = frag_len - strlen(head) - strlen(tail);
    char padding[SONOS_META_LEN * 2];
    memset(padding, 'x', pad);
    padding[pad] = '\0';
    return (size_t)snprintf(xml, cap, "%s%s%s", head, padding, tail);
}

// An entry filling meta exactly is kept with meta set; one byte more is still kept (id/title/uri
// intact, same as RES_MD_TOO_BIG) but with meta left empty, never half-copied — and the entry
// after it is still parsed.
void test_didl_parse_meta_exact_capacity(void) {
    char xml[SONOS_META_LEN * 3];
    sonos_item_t items[4];

    make_entry(xml, sizeof(xml), SONOS_META_LEN - 1);
    TEST_ASSERT_EQUAL_UINT(1, sonos_didl_parse(xml, items, 4));
    TEST_ASSERT_EQUAL_UINT(SONOS_META_LEN - 1, strlen(items[0].meta));

    size_t used = make_entry(xml, sizeof(xml), SONOS_META_LEN);
    snprintf(xml + used, sizeof(xml) - used,
             "<item id=\"FV:2/2\"><dc:title>Fits</dc:title><res>uri2</res></item>");
    TEST_ASSERT_EQUAL_UINT(2, sonos_didl_parse(xml, items, 4));
    TEST_ASSERT_EQUAL_STRING("FV:2/1", items[0].id);
    TEST_ASSERT_EQUAL_STRING("", items[0].meta);
    TEST_ASSERT_EQUAL_STRING("FV:2/2", items[1].id);
    TEST_ASSERT_EQUAL_STRING("Fits", items[1].title);
}

// A title exactly SONOS_TITLE_LEN-1 bytes fits (plus NUL); one byte more overflows
// sonos_xml_extract_tag_span's cap and the entry — like a missing id — is dropped whole, not
// truncated. SONOS_TITLE_LEN must stay large enough that this never bites a real library title.
void test_didl_parse_title_exact_capacity(void) {
    char title[SONOS_TITLE_LEN];
    memset(title, 'T', sizeof(title) - 1);
    title[sizeof(title) - 1] = '\0';

    char xml[SONOS_TITLE_LEN + 128];
    snprintf(xml, sizeof(xml), "<item id=\"FV:2/1\"><dc:title>%s</dc:title><res>u</res></item>", title);
    sonos_item_t items[2];
    TEST_ASSERT_EQUAL_UINT(1, sonos_didl_parse(xml, items, 2));
    TEST_ASSERT_EQUAL_STRING(title, items[0].title);

    char title_over[SONOS_TITLE_LEN + 1];
    memset(title_over, 'T', sizeof(title_over) - 1);
    title_over[sizeof(title_over) - 1] = '\0';
    char xml2[SONOS_TITLE_LEN + 128];
    snprintf(xml2, sizeof(xml2), "<item id=\"FV:2/1\"><dc:title>%s</dc:title><res>u</res></item>",
             title_over);
    TEST_ASSERT_EQUAL_UINT(0, sonos_didl_parse(xml2, items, 2));
}

// An entity landing on the last byte of out must be rejected, not written past it.
void test_extract_tag_entity_at_exact_capacity(void) {
    char out[3];
    TEST_ASSERT_TRUE(sonos_xml_extract_tag("<T>a&amp;</T>", "T", out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("a&", out);
    char tight[2];
    TEST_ASSERT_FALSE(sonos_xml_extract_tag("<T>a&amp;</T>", "T", tight, sizeof(tight)));
}

// cap exactly equal to the text plus its NUL must succeed; one byte less fails.
void test_extract_tag_exact_capacity(void) {
    char out[3];
    TEST_ASSERT_TRUE(sonos_xml_extract_tag("<Status>OK</Status>", "Status", out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("OK", out);
    char tight[2];
    TEST_ASSERT_FALSE(sonos_xml_extract_tag("<Status>OK</Status>", "Status", tight, sizeof(tight)));
}

// ── sonos_xml_extract_escaped_tag ────────────────────────────────────────
// TrackMetaData (AVTransport#GetPositionInfo) is a whole DIDL-Lite document escaped once to
// sit inside the SOAP response, exactly like the fixture captured from the owner's household.
// dc:title/dc:creator sit wherever the service put them — here, near the end, after res and
// albumArtURI — so extraction must not depend on how much precedes them.
static const char *k_track_meta_real =
    "<TrackMetaData>&lt;DIDL-Lite xmlns:dc=&quot;http://purl.org/dc/elements/1.1/&quot; "
    "xmlns:upnp=&quot;urn:schemas-upnp-org:metadata-1-0/upnp/&quot; "
    "xmlns:r=&quot;urn:schemas-rinconnetworks-com:metadata-1-0/&quot; "
    "xmlns=&quot;urn:schemas-upnp-org:metadata-1-0/DIDL-Lite/&quot;&gt;"
    "&lt;item id=&quot;-1&quot; parentID=&quot;-1&quot; restricted=&quot;true&quot;&gt;"
    "&lt;res protocolInfo=&quot;sonos.com-http:*:audio/mp4:*&quot; duration=&quot;0:03:06&quot;&gt;"
    "x-sonos-http:catalog%3atrack%40%7ecatalog%2f1387%2ftracks%2f346639824.mp4?sid=175"
    "&amp;amp;flags=8232&amp;amp;sn=8&lt;/res&gt;"
    "&lt;r:streamContent&gt;&lt;/r:streamContent&gt;"
    "&lt;upnp:albumArtURI&gt;/getaa?s=1&amp;amp;u=x-sonos-http%3acatalog%253atrack%2540%257ecatalog"
    "%252f1387%252ftracks%252f346639824.mp4%3fsid%3d175%26flags%3d8232%26sn%3d8&lt;/upnp:albumArtURI&gt;"
    "&lt;dc:title&gt;Du ligner din mor&lt;/dc:title&gt;"
    "&lt;upnp:class&gt;object.item.audioItem.musicTrack&lt;/upnp:class&gt;"
    "&lt;dc:creator&gt;Benjamin Hav&lt;/dc:creator&gt;"
    "&lt;upnp:album&gt;Du ligner din mor&lt;/upnp:album&gt;"
    "&lt;/item&gt;&lt;/DIDL-Lite&gt;</TrackMetaData>";

// Locates TrackMetaData's own span the way refresh_position will: via sonos_xml_find_element,
// no un-escaping of the whole document.
static bool find_meta_span(const char *xml, const char **begin, const char **end) {
    const char *open_end;
    const char *start = sonos_xml_find_element(xml, "TrackMetaData", &open_end, end);
    if (start == NULL) { return false; }
    *begin = open_end + 1;
    return true;
}

// Now Playing's path to the same field: TrackMetaData's upnp:albumArtURI sits escaped exactly
// like dc:title/dc:creator here, and refresh_position() (sonos_ctl_refresh.c) reads it the same
// way, into sonos_player_t.track_art_uri.
void test_extract_escaped_tag_real_fixture_album_art(void) {
    const char *begin, *end;
    TEST_ASSERT_TRUE(find_meta_span(k_track_meta_real, &begin, &end));

    char art[SONOS_ART_URI_LEN];
    TEST_ASSERT_TRUE(sonos_xml_extract_escaped_tag(begin, end, "upnp:albumArtURI", art, sizeof(art)));
    TEST_ASSERT_EQUAL_STRING(
        "/getaa?s=1&u=x-sonos-http%3acatalog%253atrack%2540%257ecatalog%252f1387%252ftracks"
        "%252f346639824.mp4%3fsid%3d175%26flags%3d8232%26sn%3d8",
        art);
}

void test_extract_escaped_tag_real_fixture_title_and_artist(void) {
    const char *begin, *end;
    TEST_ASSERT_TRUE(find_meta_span(k_track_meta_real, &begin, &end));

    char title[64], artist[64];
    TEST_ASSERT_TRUE(sonos_xml_extract_escaped_tag(begin, end, "dc:title", title, sizeof(title)));
    TEST_ASSERT_EQUAL_STRING("Du ligner din mor", title);
    TEST_ASSERT_TRUE(sonos_xml_extract_escaped_tag(begin, end, "dc:creator", artist, sizeof(artist)));
    TEST_ASSERT_EQUAL_STRING("Benjamin Hav", artist);
}

// Nothing queued is a valid answer: absence is reported as false, not treated as a parse
// failure by the caller (refresh_position leaves the fields at their pre-cleared "").
void test_extract_escaped_tag_absent_fields(void) {
    const char *xml =
        "<TrackMetaData>&lt;DIDL-Lite&gt;&lt;item id=&quot;-1&quot;&gt;"
        "&lt;res&gt;x-sonos-http:nothing&lt;/res&gt;"
        "&lt;/item&gt;&lt;/DIDL-Lite&gt;</TrackMetaData>";
    const char *begin, *end;
    TEST_ASSERT_TRUE(find_meta_span(xml, &begin, &end));

    char out[64];
    TEST_ASSERT_FALSE(sonos_xml_extract_escaped_tag(begin, end, "dc:title", out, sizeof(out)));
    TEST_ASSERT_FALSE(sonos_xml_extract_escaped_tag(begin, end, "dc:creator", out, sizeof(out)));
}

// The value itself carries an escaped entity: "AC&amp;amp;DC" is a literal '&' escaped once for
// DIDL-Lite's own XML, then again for TrackMetaData's SOAP text — proving the un-escape of the
// found value, not just the tag-delimiter match.
void test_extract_escaped_tag_unescapes_value_entity(void) {
    const char *xml =
        "<TrackMetaData>&lt;DIDL-Lite&gt;&lt;item&gt;"
        "&lt;dc:creator&gt;AC&amp;amp;DC&lt;/dc:creator&gt;"
        "&lt;/item&gt;&lt;/DIDL-Lite&gt;</TrackMetaData>";
    const char *begin, *end;
    TEST_ASSERT_TRUE(find_meta_span(xml, &begin, &end));

    char out[64];
    TEST_ASSERT_TRUE(sonos_xml_extract_escaped_tag(begin, end, "dc:creator", out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("AC&DC", out);
}

// A document far longer than any buffer sonos_ctl_refresh.c used to keep (768 B) must still
// yield the field once it is reached — the size of the document stops deciding the outcome.
void test_extract_escaped_tag_document_longer_than_any_buffer(void) {
    size_t pad_len = SONOS_META_LEN * 3;
    char *xml = malloc(pad_len + 256);
    TEST_ASSERT_NOT_NULL(xml);

    size_t off = (size_t)sprintf(xml, "<TrackMetaData>&lt;DIDL-Lite&gt;&lt;item&gt;&lt;desc&gt;");
    memset(xml + off, 'x', pad_len);
    off += pad_len;
    off += (size_t)sprintf(xml + off,
        "&lt;/desc&gt;&lt;dc:title&gt;Du ligner din mor&lt;/dc:title&gt;"
        "&lt;dc:creator&gt;Benjamin Hav&lt;/dc:creator&gt;"
        "&lt;/item&gt;&lt;/DIDL-Lite&gt;</TrackMetaData>");

    const char *begin, *end;
    TEST_ASSERT_TRUE(find_meta_span(xml, &begin, &end));

    char title[64], artist[64];
    TEST_ASSERT_TRUE(sonos_xml_extract_escaped_tag(begin, end, "dc:title", title, sizeof(title)));
    TEST_ASSERT_EQUAL_STRING("Du ligner din mor", title);
    TEST_ASSERT_TRUE(sonos_xml_extract_escaped_tag(begin, end, "dc:creator", artist, sizeof(artist)));
    TEST_ASSERT_EQUAL_STRING("Benjamin Hav", artist);

    free(xml);
}

// ── sonos_is_transport_placeholder ───────────────────────────────────────
// The owner saw "..BUFFERING.." stand in for a track title while a stream was starting up —
// the player's own transport status, not a title. Recognised structurally so the rest of the
// family (TRANSITIONING, CONNECTING, ...) is caught too, not just this one string.
void test_is_transport_placeholder_buffering(void) {
    TEST_ASSERT_TRUE(sonos_is_transport_placeholder("..BUFFERING.."));
}

void test_is_transport_placeholder_family(void) {
    TEST_ASSERT_TRUE(sonos_is_transport_placeholder("..TRANSITIONING.."));
    TEST_ASSERT_TRUE(sonos_is_transport_placeholder("..CONNECTING.."));
    TEST_ASSERT_TRUE(sonos_is_transport_placeholder("..SUB_ACTIVE.."));
}

void test_is_transport_placeholder_rejects_real_content(void) {
    TEST_ASSERT_FALSE(sonos_is_transport_placeholder("P3 - Now Playing"));
    TEST_ASSERT_FALSE(sonos_is_transport_placeholder(""));
    TEST_ASSERT_FALSE(sonos_is_transport_placeholder("Love Sex Magic"));
}

void test_is_transport_placeholder_rejects_near_misses(void) {
    TEST_ASSERT_FALSE(sonos_is_transport_placeholder("..Buffering.."));      // not all caps
    TEST_ASSERT_FALSE(sonos_is_transport_placeholder("..BUFFER1NG.."));     // digit inside
    TEST_ASSERT_FALSE(sonos_is_transport_placeholder("...."));              // nothing between
    TEST_ASSERT_FALSE(sonos_is_transport_placeholder("_"));                 // border with nothing inside
}

// The owner's second sighting: "_BUFFERING" — a single leading underscore, no dots at all.
// Same family, a different border. The rule is structural: a run of '.'/'_' border on at least
// one side, all-caps-and-underscore content of at least two characters inside. Two dots on both
// sides was never the point; a Sonos transport sentinel is "state text set off from a title by
// punctuation it has no business wearing", not one exact bracketing.
void test_is_transport_placeholder_single_sided_border(void) {
    TEST_ASSERT_TRUE(sonos_is_transport_placeholder("_BUFFERING"));         // leading underscore only
    TEST_ASSERT_TRUE(sonos_is_transport_placeholder("BUFFERING_"));        // trailing underscore only
    TEST_ASSERT_TRUE(sonos_is_transport_placeholder(".BUFFERING."));       // one dot each side
    TEST_ASSERT_TRUE(sonos_is_transport_placeholder("..BUFFERING"));       // dots on the left only
    TEST_ASSERT_TRUE(sonos_is_transport_placeholder("BUFFERING.."));       // dots on the right only
    TEST_ASSERT_TRUE(sonos_is_transport_placeholder("_SUB_ACTIVE_"));      // underscore border, underscore inside
}

// A real title that happens to be all-caps must still play: with no leading or trailing '.'/'_'
// at all, there is nothing marking it as transport state rather than somebody's chosen title —
// an artist's taste for irony (a track actually called "BUFFERING") is not this codebase's to
// overrule, so a bare uppercase word, border or not, is left alone.
void test_is_transport_placeholder_rejects_bare_uppercase_title(void) {
    TEST_ASSERT_FALSE(sonos_is_transport_placeholder("BUFFERING"));
    TEST_ASSERT_FALSE(sonos_is_transport_placeholder("TRANSITIONING"));
}

// ── sonos_track_title_from_meta ──────────────────────────────────────────
// Real GetPositionInfo TrackMetaData for Bathroom paused on the DR P3 favorite (rawpos,
// captured live): r:streamContent present but empty (nothing currently announced) and
// upnp:class the bare "object.item" — Sonos has no real item to report, only the stream's own
// URI echoed into dc:title. This is the exact case the knob used to show as a path.
static const char *k_track_meta_real_radio_silent =
    "<TrackMetaData>&lt;DIDL-Lite xmlns:dc=&quot;http://purl.org/dc/elements/1.1/&quot; "
    "xmlns:upnp=&quot;urn:schemas-upnp-org:metadata-1-0/upnp/&quot; "
    "xmlns:r=&quot;urn:schemas-rinconnetworks-com:metadata-1-0/&quot; "
    "xmlns=&quot;urn:schemas-upnp-org:metadata-1-0/DIDL-Lite/&quot;&gt;"
    "&lt;item id=&quot;-1&quot; parentID=&quot;-1&quot; restricted=&quot;true&quot;&gt;"
    "&lt;res protocolInfo=&quot;x-rincon-mp3radio:*:*:*&quot;&gt;"
    "x-rincon-mp3radio://https://live-icy.dr.dk/A/A05H.mp3?dw=600&amp;amp;portalid=DRSonos&lt;/res&gt;"
    "&lt;r:streamContent&gt;&lt;/r:streamContent&gt;"
    "&lt;dc:title&gt;A05H.mp3?dw=600&amp;amp;portalid=DRSonos&lt;/dc:title&gt;"
    "&lt;upnp:class&gt;object.item&lt;/upnp:class&gt;"
    "&lt;/item&gt;&lt;/DIDL-Lite&gt;</TrackMetaData>";

void test_track_title_radio_silent_needs_source(void) {
    const char *begin, *end;
    TEST_ASSERT_TRUE(find_meta_span(k_track_meta_real_radio_silent, &begin, &end));

    char out[64], artist[64];
    TEST_ASSERT_EQUAL(SONOS_TRACK_TITLE_NEEDS_SOURCE,
                       sonos_track_title_from_meta(begin, end, out, sizeof(out), artist, sizeof(artist)));
    TEST_ASSERT_EQUAL_STRING("", out);
}

// k_track_meta_real (above): the same household's real service track, upnp:class
// "object.item.audioItem.musicTrack" and r:streamContent also present-but-empty — proving the
// rule cannot key off r:streamContent's mere presence (both fixtures have it) and must read
// upnp:class instead.
void test_track_title_real_track_uses_own_title(void) {
    const char *begin, *end;
    TEST_ASSERT_TRUE(find_meta_span(k_track_meta_real, &begin, &end));

    char out[64], artist[64];
    TEST_ASSERT_EQUAL(SONOS_TRACK_TITLE_OK,
                       sonos_track_title_from_meta(begin, end, out, sizeof(out), artist, sizeof(artist)));
    TEST_ASSERT_EQUAL_STRING("Du ligner din mor", out);
}

// The owner's reported bug: a stream starting up sends "..BUFFERING.." as r:streamContent
// instead of a real announcement. upnp:class is the bare "object.item" (nothing concrete to
// report either), so the right answer is NEEDS_SOURCE — let the caller hold the last known
// title or fetch the source's own name — never the sentinel itself.
void test_track_title_buffering_placeholder_needs_source(void) {
    const char *xml =
        "<TrackMetaData>&lt;DIDL-Lite&gt;&lt;item&gt;"
        "&lt;r:streamContent&gt;..BUFFERING..&lt;/r:streamContent&gt;"
        "&lt;upnp:class&gt;object.item&lt;/upnp:class&gt;"
        "&lt;/item&gt;&lt;/DIDL-Lite&gt;</TrackMetaData>";
    const char *begin, *end;
    TEST_ASSERT_TRUE(find_meta_span(xml, &begin, &end));

    char out[64], artist[64];
    TEST_ASSERT_EQUAL(SONOS_TRACK_TITLE_NEEDS_SOURCE,
                       sonos_track_title_from_meta(begin, end, out, sizeof(out), artist, sizeof(artist)));
    TEST_ASSERT_EQUAL_STRING("", out);
}

// Same sentinel, but TrackMetaData still names a real item underneath (a library track whose
// next announcement just hasn't landed) — the item's own dc:title must win, not the sentinel
// and not NEEDS_SOURCE.
void test_track_title_buffering_placeholder_falls_through_to_dc_title(void) {
    const char *xml =
        "<TrackMetaData>&lt;DIDL-Lite&gt;&lt;item&gt;"
        "&lt;r:streamContent&gt;..BUFFERING..&lt;/r:streamContent&gt;"
        "&lt;dc:title&gt;Du ligner din mor&lt;/dc:title&gt;"
        "&lt;upnp:class&gt;object.item.audioItem.musicTrack&lt;/upnp:class&gt;"
        "&lt;/item&gt;&lt;/DIDL-Lite&gt;</TrackMetaData>";
    const char *begin, *end;
    TEST_ASSERT_TRUE(find_meta_span(xml, &begin, &end));

    char out[64], artist[64];
    TEST_ASSERT_EQUAL(SONOS_TRACK_TITLE_OK,
                       sonos_track_title_from_meta(begin, end, out, sizeof(out), artist, sizeof(artist)));
    TEST_ASSERT_EQUAL_STRING("Du ligner din mor", out);
}

// Synthetic, not a device capture: r:streamContent's own documented meaning (the live
// announcement) wins outright once non-empty, regardless of upnp:class or dc:title — this
// path is not yet confirmed against real bytes (it needs a station announcing something, which
// this household's one speaker was not doing during capture). The station's own text now also
// splits into artist/title (sonos_split_stream_announcement) rather than landing whole on the
// title line.
void test_track_title_nonempty_stream_content_wins(void) {
    const char *xml =
        "<TrackMetaData>&lt;DIDL-Lite&gt;&lt;item&gt;"
        "&lt;r:streamContent&gt;P3 - Now Playing&lt;/r:streamContent&gt;"
        "&lt;dc:title&gt;ignored.mp3&lt;/dc:title&gt;"
        "&lt;upnp:class&gt;object.item&lt;/upnp:class&gt;"
        "&lt;/item&gt;&lt;/DIDL-Lite&gt;</TrackMetaData>";
    const char *begin, *end;
    TEST_ASSERT_TRUE(find_meta_span(xml, &begin, &end));

    char out[64], artist[64];
    TEST_ASSERT_EQUAL(SONOS_TRACK_TITLE_OK,
                       sonos_track_title_from_meta(begin, end, out, sizeof(out), artist, sizeof(artist)));
    TEST_ASSERT_EQUAL_STRING("Now Playing", out);
    TEST_ASSERT_EQUAL_STRING("P3", artist);
}

// ── sonos_split_stream_announcement ──────────────────────────────────────
// Real DR P3 shape (rawpos capture): empty album leaves a leading "/", then the artist list,
// then " - ", then the title. The album is dropped — there is no album line to show it on —
// and only picked up as "whatever precedes the first '/' " once a " - " confirms the rest is
// really artist/title, never on its own.
void test_split_stream_dr_p3_empty_album(void) {
    char title[64], artist[64];
    sonos_split_stream_announcement("/ Ciara, Justin Timberlake - Love Sex Magic",
                                     title, sizeof(title), artist, sizeof(artist));
    TEST_ASSERT_EQUAL_STRING("Love Sex Magic", title);
    TEST_ASSERT_EQUAL_STRING("Ciara, Justin Timberlake", artist);
}

// Same shape, album present: the text before the first "/" is discarded, not shown anywhere.
void test_split_stream_with_album_present(void) {
    char title[64], artist[64];
    sonos_split_stream_announcement("Justified / Justin Timberlake - Love Sex Magic",
                                     title, sizeof(title), artist, sizeof(artist));
    TEST_ASSERT_EQUAL_STRING("Love Sex Magic", title);
    TEST_ASSERT_EQUAL_STRING("Justin Timberlake", artist);
}

// Only a title, no separators at all: nothing to split on, so the whole string is the title
// and the artist stays empty rather than guessed.
void test_split_stream_title_only(void) {
    char title[64], artist[64];
    sonos_split_stream_announcement("Love Sex Magic", title, sizeof(title), artist, sizeof(artist));
    TEST_ASSERT_EQUAL_STRING("Love Sex Magic", title);
    TEST_ASSERT_EQUAL_STRING("", artist);
}

// Artist and title, no album field at all (no leading "/"): splits on " - " same as the DR P3
// shape, just without anything to drop first.
void test_split_stream_artist_and_title_no_album(void) {
    char title[64], artist[64];
    sonos_split_stream_announcement("Ciara, Justin Timberlake - Love Sex Magic",
                                     title, sizeof(title), artist, sizeof(artist));
    TEST_ASSERT_EQUAL_STRING("Love Sex Magic", title);
    TEST_ASSERT_EQUAL_STRING("Ciara, Justin Timberlake", artist);
}

// The track title itself contains " - " (a live cut's own name). Splitting on the FIRST " - "
// still lands the artist correctly and keeps the rest of the title whole; splitting on the
// LAST " - " instead — the naive approach this guards against — would cut "Say It Ain't So"
// off the artist side and leave only "MTV Unplugged" as the title.
void test_split_stream_hyphen_inside_title_uses_first_separator(void) {
    char title[64], artist[64];
    sonos_split_stream_announcement("Weezer - Say It Ain't So - MTV Unplugged",
                                     title, sizeof(title), artist, sizeof(artist));
    TEST_ASSERT_EQUAL_STRING("Say It Ain't So - MTV Unplugged", title);
    TEST_ASSERT_EQUAL_STRING("Weezer", artist);
}

// A "/" with nothing after it that looks like "artist - title" is not confidently an album
// either — without a " - " to confirm the shape, the whole original string (slash included)
// stays on the title line rather than guessing which side is the album.
void test_split_stream_slash_without_dash_is_left_whole(void) {
    char title[64], artist[64];
    sonos_split_stream_announcement("Traffic Update / No music right now",
                                     title, sizeof(title), artist, sizeof(artist));
    TEST_ASSERT_EQUAL_STRING("Traffic Update / No music right now", title);
    TEST_ASSERT_EQUAL_STRING("", artist);
}

// ── sonos_hms_to_seconds / sonos_seconds_to_mss ──────────────────────────
void test_hms_to_seconds_basic(void) {
    uint32_t sec = 0;
    TEST_ASSERT_TRUE(sonos_hms_to_seconds("0:01:42", &sec));
    TEST_ASSERT_EQUAL_UINT32(102, sec);
}

void test_hms_to_seconds_hours(void) {
    uint32_t sec = 0;
    TEST_ASSERT_TRUE(sonos_hms_to_seconds("1:02:03", &sec));
    TEST_ASSERT_EQUAL_UINT32(3723, sec);
}

void test_hms_to_seconds_zero(void) {
    uint32_t sec = 123;
    TEST_ASSERT_TRUE(sonos_hms_to_seconds("0:00:00", &sec));
    TEST_ASSERT_EQUAL_UINT32(0, sec);
}

void test_hms_to_seconds_rejects_garbage(void) {
    uint32_t sec = 0;
    TEST_ASSERT_FALSE(sonos_hms_to_seconds("NOT_IMPLEMENTED", &sec));
    TEST_ASSERT_FALSE(sonos_hms_to_seconds("", &sec));
    TEST_ASSERT_FALSE(sonos_hms_to_seconds("1:2", &sec));
}

void test_seconds_to_mss_basic(void) {
    char out[12];
    sonos_seconds_to_mss(102, out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("1:42", out);
}

void test_seconds_to_mss_pads_seconds(void) {
    char out[12];
    sonos_seconds_to_mss(65, out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("1:05", out);
}

void test_seconds_to_mss_long_duration_minutes_not_padded(void) {
    char out[12];
    sonos_seconds_to_mss(3723, out, sizeof(out));  // 62:03, matching a 1h02m03s track
    TEST_ASSERT_EQUAL_STRING("62:03", out);
}

void test_seconds_to_mss_zero(void) {
    char out[12];
    sonos_seconds_to_mss(0, out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("0:00", out);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_extract_tag_simple);
    RUN_TEST(test_extract_tag_unescapes_entities);
    RUN_TEST(test_extract_tag_with_attributes_on_open_tag);
    RUN_TEST(test_extract_tag_missing);
    RUN_TEST(test_extract_tag_too_small_buffer);
    RUN_TEST(test_didl_parse_two_items);
    RUN_TEST(test_didl_parse_reads_queue_track_artist);
    RUN_TEST(test_didl_parse_leaves_artist_empty_when_absent);
    RUN_TEST(test_didl_parse_leaves_art_uri_empty_when_absent);
    RUN_TEST(test_didl_parse_oversized_art_uri_dropped_cleanly);
    RUN_TEST(test_didl_parse_stops_at_capacity);
    RUN_TEST(test_didl_parse_empty_result);
    RUN_TEST(test_didl_parse_malformed_no_items);
    RUN_TEST(test_didl_parse_skips_item_missing_id);
    RUN_TEST(test_didl_parse_meta_keeps_entities_escaped);
    RUN_TEST(test_didl_parse_favorite_meta_comes_from_res_md);
    RUN_TEST(test_didl_parse_skips_favorite_with_unterminated_res_md);
    RUN_TEST(test_didl_parse_favorite_with_oversized_res_md_still_lists);
    RUN_TEST(test_drop_unplayable_removes_favorite_with_empty_meta);
    RUN_TEST(test_drop_unplayable_keeps_playlists_with_empty_meta);
    RUN_TEST(test_drop_unplayable_preserves_order_of_survivors);
    RUN_TEST(test_drop_unplayable_empty_list);
    RUN_TEST(test_didl_parse_container_entries);
    RUN_TEST(test_didl_parse_saved_queue_containers_without_res);
    RUN_TEST(test_didl_parse_real_saved_queue_container);
    RUN_TEST(test_didl_parse_meta_exact_capacity);
    RUN_TEST(test_didl_parse_real_queue_long_title_entry_still_lists);
    RUN_TEST(test_didl_parse_title_exact_capacity);
    RUN_TEST(test_extract_tag_exact_capacity);
    RUN_TEST(test_extract_tag_entity_at_exact_capacity);
    RUN_TEST(test_extract_escaped_tag_real_fixture_album_art);
    RUN_TEST(test_extract_escaped_tag_real_fixture_title_and_artist);
    RUN_TEST(test_extract_escaped_tag_absent_fields);
    RUN_TEST(test_extract_escaped_tag_unescapes_value_entity);
    RUN_TEST(test_extract_escaped_tag_document_longer_than_any_buffer);
    RUN_TEST(test_is_transport_placeholder_buffering);
    RUN_TEST(test_is_transport_placeholder_family);
    RUN_TEST(test_is_transport_placeholder_rejects_real_content);
    RUN_TEST(test_is_transport_placeholder_rejects_near_misses);
    RUN_TEST(test_is_transport_placeholder_single_sided_border);
    RUN_TEST(test_is_transport_placeholder_rejects_bare_uppercase_title);
    RUN_TEST(test_track_title_buffering_placeholder_needs_source);
    RUN_TEST(test_track_title_buffering_placeholder_falls_through_to_dc_title);
    RUN_TEST(test_track_title_radio_silent_needs_source);
    RUN_TEST(test_track_title_real_track_uses_own_title);
    RUN_TEST(test_track_title_nonempty_stream_content_wins);
    RUN_TEST(test_split_stream_dr_p3_empty_album);
    RUN_TEST(test_split_stream_with_album_present);
    RUN_TEST(test_split_stream_title_only);
    RUN_TEST(test_split_stream_artist_and_title_no_album);
    RUN_TEST(test_split_stream_hyphen_inside_title_uses_first_separator);
    RUN_TEST(test_split_stream_slash_without_dash_is_left_whole);
    RUN_TEST(test_hms_to_seconds_basic);
    RUN_TEST(test_hms_to_seconds_hours);
    RUN_TEST(test_hms_to_seconds_zero);
    RUN_TEST(test_hms_to_seconds_rejects_garbage);
    RUN_TEST(test_seconds_to_mss_basic);
    RUN_TEST(test_seconds_to_mss_pads_seconds);
    RUN_TEST(test_seconds_to_mss_long_duration_minutes_not_padded);
    RUN_TEST(test_seconds_to_mss_zero);
    return UNITY_END();
}
