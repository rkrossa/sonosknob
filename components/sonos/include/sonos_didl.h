#pragma once
// Reads values back out of Sonos XML: UPnP response bodies and DIDL-Lite listings.
// Pure string parsing: no sockets, no malloc. Caller owns every output buffer.

#include "sonos_types.h"

// Extracts the text of the first <tag>...</tag> (or <tag attrs>...</tag>) found
// in xml, un-escaping &amp; &lt; &gt; &quot; &apos; into out. Returns false,
// leaving out unspecified, if the tag is missing or its unescaped text would
// not fit in cap bytes including the NUL (never truncated).
bool sonos_xml_extract_tag(const char *xml, const char *tag, char *out, size_t cap);

// Bounded sibling of sonos_xml_extract_tag: the same search and un-escape, but confined to
// [begin, end) so a tag missing from this span is never satisfied by the same tag further
// along in the document — e.g. one DIDL-Lite entry's <dc:title> must not answer for another's.
bool sonos_xml_extract_tag_span(const char *begin, const char *end, const char *tag, char *out,
                                  size_t cap);

// Locates the next <tag ...>...</tag> element (exact name match, self-closing "<tag .../>"
// also accepted) at or after p. On success returns its '<', sets *open_end to the '>' closing
// the open tag and *end to just past the element's own close — the matching </tag>, or that
// same '>' when the open tag self-closes. NULL when no complete element remains.
const char *sonos_xml_find_element(const char *p, const char *tag, const char **open_end,
                                     const char **end);

// Extracts attr's unescaped value from within [tag_start, tag_end) — typically the span
// sonos_xml_find_element produced (its return value and *open_end). False if the attribute is
// absent or its unescaped value would not fit cap.
bool sonos_xml_extract_attr(const char *tag_start, const char *tag_end, const char *attr,
                              char *out, size_t cap);

// Extracts a dc:title/dc:creator-shaped field from [begin,end) — a span whose own tag
// delimiters are themselves XML-escaped once, e.g. "&lt;dc:title&gt;", because the containing
// SOAP field (AVTransport#GetPositionInfo's TrackMetaData) escapes the whole DIDL-Lite document
// as text. Matches the escaped delimiters directly rather than un-escaping the document first,
// so the size of that document never decides whether the field is found. Un-escapes the matched
// value twice into out — once for the containing escape, once for DIDL-Lite's own — and fails
// (leaving out unspecified) if the tag is absent in [begin,end) or the value does not fit cap.
bool sonos_xml_extract_escaped_tag(const char *begin, const char *end, const char *tag,
                                     char *out, size_t cap);

// True when `s` is one of Sonos's own transport-status sentinels sitting where
// r:streamContent's real announcement would be — "..BUFFERING..", "..TRANSITIONING..",
// "..CONNECTING..", the bare "_BUFFERING" seen leading a different stream, and the rest of that
// family. Recognised structurally, not by an explicit list, so a sentinel this codebase has
// never named still gets caught: a run of one or more '.'/'_' bordering the text on at least one
// side (both sides, one side, dots, underscores, any mix — the border is what marks it, not its
// exact shape), with nothing but uppercase letters and underscores inside. A bare word with no
// border at all is left alone — that is a real title's shape, including the edge case of a track
// genuinely titled "BUFFERING" — so the trade this rule makes is: a transport state is always
// bordered on the wire, a title never is.
bool sonos_is_transport_placeholder(const char *s);

// The one rule for what Now Playing's title line shows, read from TrackMetaData's span
// (GetPositionInfo) alone. Three fields, read for what each one means, never for how its text
// looks against the res URI:
//   - r:streamContent, when non-empty and not one of sonos_is_transport_placeholder()'s
//     transport-status sentinels, is the current live announcement (radio/line-in) — the
//     freshest "what is playing" text there is, and wins outright.
//   - Otherwise, upnp:class says what kind of item TrackMetaData actually describes. A real
//     kind (anything more specific than the bare "object.item", e.g.
//     "object.item.audioItem.musicTrack") means dc:title here is that item's own title — a
//     library/service track's real name, exactly as already worked for titles that were already
//     right.
//   - The bare "object.item" means Sonos has nothing concrete to report for the current item
//     (a live stream between announcements): there is no name here to take, because this is a
//     stream with no further "it", not NEEDS_SOURCE guessed from how the URI reads out.
// Returns SONOS_TRACK_TITLE_OK with out filled, or SONOS_TRACK_TITLE_NEEDS_SOURCE (out left
// empty) when the caller must still supply the source's own chosen name — GetMediaInfo's
// CurrentURIMetaData dc:title, e.g. a favorite's station name or a playlist's name — because
// nothing in this response names it.
typedef enum {
    SONOS_TRACK_TITLE_OK = 0,
    SONOS_TRACK_TITLE_NEEDS_SOURCE,
} sonos_track_title_result_t;

sonos_track_title_result_t sonos_track_title_from_meta(const char *meta_begin, const char *meta_end,
                                                         char *out, size_t cap,
                                                         char *artist, size_t artist_cap);

// A stream's own announcement (r:streamContent) runs album, artist and title together with
// whatever separators the station chose, e.g. DR P3's "<album> / <artist> - <title>" with an
// empty album leaving a leading "/". Splits it into title and artist for the now-playing
// title/artist lines — see sonos_didl.c for the rule and why it reads first " - ", never last.
// Never fails: where the shape can't be told apart, the whole announcement lands on title and
// artist is left empty, since a wrong artist is worse than an absent one.
void sonos_split_stream_announcement(const char *announcement, char *title, size_t title_cap,
                                      char *artist, size_t artist_cap);

// Parses a DIDL-Lite listing (already XML-unescaped, e.g. the output of
// sonos_xml_extract_tag(response, "Result", ...)) into items[0..cap). Each
// <item id="..."> (favorites) or <container id="..."> (saved-queue playlists)
// yields id (the attribute), title (<dc:title>), uri (<res>, left empty when
// a <container> has none — e.g. a saved-queue playlist, played by its id
// rather than by any <res> in the listing; an <item> with no <res> is
// skipped, since an item is itself the resource) and meta — the
// metadata to replay as CurrentURIMetaData, still XML-escaped exactly once
// because sonos_soap_set_av_transport_uri escapes it once more on the way out.
// meta is the entry's <r:resMD> document where the entry has one (favorites:
// that, not the <item> wrapper, is what a Sonos player needs to play a
// streaming or radio favorite), otherwise the entry's own fragment.
// An entry whose id/title/uri would overflow, or whose r:resMD is announced but never closed
// (a Browse reply cut off mid-entry), is skipped entirely, never truncated. An entry whose
// r:resMD is well-formed but too big to fit meta is still listed — id/title/uri come from the
// entry itself, never from meta — with meta left empty (meta[0] == '\0'), never a truncated
// fragment standing in for real metadata; the caller can detect this (sonos_didl_drop_unplayable)
// and drop it, since that favorite has nothing to play. Stops at cap items. Returns the number
// written.
size_t sonos_didl_parse(const char *didl_xml, sonos_item_t *items, size_t cap);

// Compacts items[0..count) in place, dropping every favorite entry sonos_item_is_playable
// (sonos_model.h) calls unplayable — in practice, one sonos_didl_parse left with no meta
// (meta[0] == '\0') — the owner's own rule: a favorite the knob cannot reach is not shown rather
// than shown refusing. is_playlists says whether this whole batch came from SQ: (saved-queue
// playlists), which play off their own uri regardless of meta and are never dropped for this
// reason — the same distinction sonos_model_set_list stamps into is_container, read here as a
// parameter because this runs before that stamp exists. Preserves the order of the entries kept.
// Returns the new count.
size_t sonos_didl_drop_unplayable(sonos_item_t *items, size_t count, bool is_playlists);

// AVTransport#GetPositionInfo reports RelTime/TrackDuration as "H+:MM:SS" (hours unbounded,
// minutes/seconds always two digits). Parses that into total seconds. False (leaving *out_sec
// unspecified) on anything that is not that shape — a missing field reported as "NOT_IMPLEMENTED"
// by some players must not be read back as 0:00 and mistaken for real data.
bool sonos_hms_to_seconds(const char *hms, uint32_t *out_sec);

// The inverse, for display: seconds -> "M:SS" (minutes unbounded, seconds always two digits) —
// what the Now Playing progress bar shows either side of the bar, not hh:mm:ss. Never fails:
// out must be at least 12 bytes (fits a plausible duration; snprintf truncates silently beyond
// that, which is acceptable for a label no field is parsed back from).
void sonos_seconds_to_mss(uint32_t seconds, char *out, size_t cap);
