#pragma once
// app_art_format — what an album-art body actually is, and whether it is small enough to decode.
// Pure: no ESP-IDF, no LVGL. The one place that names a wire format, read from the image's own
// magic bytes; a server's Content-Type is a hint and is not consulted (Sonos players and the
// radio CDNs behind them both get it wrong, and a redirect can change the format underneath it).
//
// Adding a format means adding a row to s_magic in app_art_format.c and a decoder behind
// app_art_decode.h — never a second place that asks "is this a PNG?".
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    APP_ART_FORMAT_UNKNOWN = 0,
    APP_ART_FORMAT_JPEG,  // FF D8 FF
    APP_ART_FORMAT_PNG,   // 89 50 4E 47 0D 0A 1A 0A
} app_art_format_t;

// The format of `data[0..len)`, from its leading bytes. APP_ART_FORMAT_UNKNOWN for anything else,
// including a body too short to carry a magic number (an error page, an empty 200, a truncated
// fetch).
app_art_format_t app_art_format_sniff(const uint8_t *data, size_t len);

// ------------------------------------------------------------------------------- PNG size --
//
// JPEG needs none of this: TJpgDec streams MCU by MCU, so app_art_jpeg.c never holds a full
// frame whatever the source size. A PNG is one zlib stream over the whole image — it cannot be
// consumed in pieces — so the size question has to be answered from the header, BEFORE a
// decoder is handed the body, and an image too big is refused in favour of the fallback glyph.

typedef struct {
    uint32_t w, h;
    uint8_t bit_depth;   // 1, 2, 4, 8 or 16
    uint8_t color_type;  // 0 grey, 2 rgb, 3 palette, 4 grey+alpha, 6 rgba
    bool interlaced;     // Adam7: costs a second full-size pass
} app_art_png_info_t;

// Largest side app_art_png_header() will report. Well past anything a 34 px thumbnail could use;
// it is here so w * h * bytes-per-pixel cannot overflow size_t on a 32-bit target.
#define APP_ART_PNG_MAX_SIDE 8192u

// Reads IHDR out of `data[0..len)`. False when the signature, the IHDR chunk, or the declared
// bit-depth/colour-type pair is not a valid PNG, or a side is 0 or over APP_ART_PNG_MAX_SIDE.
bool app_art_png_header(const uint8_t *data, size_t len, app_art_png_info_t *out);

// Peak heap a full decode of this image needs, in bytes: the inflated scanlines — a filter
// byte plus one packed row per image row — which is the only large buffer app_art_png.c
// allocates. There is no second, full-size RGB or RGBA frame: app_art_png_render() unfilters
// in place and writes the thumbnail straight out of those rows. The compressed body is not
// counted here; it is bounded by app_musik_art.c's own COMPRESSED_CAP, the ceiling the JPEG
// path already fetches under.
size_t app_art_png_decode_bytes(const app_art_png_info_t *info);

// Whether app_art_png.c can decode this image at all: 8 bits per channel and not interlaced.
// Both restrictions are the same bargain the budget makes — a 34x34 thumbnail cannot show what
// 16-bit channels carry, and Adam7 would need a second full-size pass to put the pixels back in
// order. Every PNG this household's art has produced is 8-bit and progressive-free; anything
// else keeps its fallback glyph rather than growing a decoder nothing asks for.
bool app_art_png_supported(const app_art_png_info_t *info);

// The decode budget, and the whole reason an image can be refused.
//
// 2 MiB, against ~6 MB of PSRAM free once the firmware is up (main.c logs the figure at boot)
// and one fetch in flight ever (app_art_decide.h), so this is a transient third of the free
// pool and is never multiplied by a list's worth of rows. What it buys at the top end is
// already more than the destination can show: the thumbnail is 34x34 (APP_MUSIK_ART_DIM) and
// the downsample is nearest-neighbour, so detail beyond a few hundred pixels a side is thrown
// away unread. It admits every station logo on this household (145x145 RGBA8, 84,245 B), a
// 600x600 RGBA8 cover (1.4 MB) and any RGBA8 image up to 723x723; it refuses a 1500x1500 one
// (9 MB) rather than attempting it, and a refusal costs the row its fallback glyph instead of
// a failed multi-megabyte allocation on the worker task.
#define APP_ART_DECODE_BUDGET_BYTES (2u * 1024u * 1024u)

// Whether this image may be decoded: app_art_png_decode_bytes() within APP_ART_DECODE_BUDGET_BYTES.
bool app_art_png_within_budget(const app_art_png_info_t *info);
