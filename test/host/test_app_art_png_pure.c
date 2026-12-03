// Host unit tests for app_art_png_pure (components/app/app_art_png_pure.c): the chunk walk
// over a fetched PNG body, the per-row filter undo, and the thumbnail written out of the
// result. The inflate between those two halves is the ROM's (app_art_png.c) and is not here;
// everything these tests feed in is already-inflated scanlines, byte for byte what the
// decompressor hands over.
#include <stdio.h>
#include <string.h>
#include "unity.h"
#include "app_art_png_pure.h"

#define BG 0x262A2D  // KNOB_SKAAL, the art box's own background (app_screen_musik.c)

static const uint8_t k_sig[8] = { 0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A };

// ------------------------------------------------------------------ a stream to walk --

static uint8_t s_stream[512];
static size_t s_len;

static void stream_begin(void) {
    memcpy(s_stream, k_sig, sizeof(k_sig));
    s_len = sizeof(k_sig);
}

static void stream_chunk(const char *type, const uint8_t *payload, size_t n) {
    s_stream[s_len++] = (uint8_t)(n >> 24);
    s_stream[s_len++] = (uint8_t)(n >> 16);
    s_stream[s_len++] = (uint8_t)(n >> 8);
    s_stream[s_len++] = (uint8_t)n;
    memcpy(s_stream + s_len, type, 4);
    s_len += 4;
    if (n) { memcpy(s_stream + s_len, payload, n); s_len += n; }
    memset(s_stream + s_len, 0, 4);  // crc, not checked
    s_len += 4;
}

void setUp(void) { stream_begin(); }
void tearDown(void) {}

void test_chunk_walk_reports_every_chunk_in_order_and_stops_at_iend(void) {
    const uint8_t ihdr[13] = { 0 };
    const uint8_t idat_a[3] = { 1, 2, 3 };
    const uint8_t idat_b[2] = { 4, 5 };
    stream_chunk("IHDR", ihdr, sizeof(ihdr));
    stream_chunk("IDAT", idat_a, sizeof(idat_a));
    stream_chunk("IDAT", idat_b, sizeof(idat_b));
    stream_chunk("IEND", NULL, 0);

    size_t pos = 0;
    app_art_png_chunk_t c;
    TEST_ASSERT_TRUE(app_art_png_chunk_next(s_stream, s_len, &pos, &c));
    TEST_ASSERT_EQUAL_STRING("IHDR", c.type);
    TEST_ASSERT_EQUAL_UINT32(13, c.len);

    TEST_ASSERT_TRUE(app_art_png_chunk_next(s_stream, s_len, &pos, &c));
    TEST_ASSERT_EQUAL_STRING("IDAT", c.type);
    TEST_ASSERT_EQUAL_UINT32(3, c.len);
    TEST_ASSERT_EQUAL_UINT8(1, c.data[0]);
    TEST_ASSERT_EQUAL_UINT8(3, c.data[2]);

    TEST_ASSERT_TRUE(app_art_png_chunk_next(s_stream, s_len, &pos, &c));
    TEST_ASSERT_EQUAL_STRING("IDAT", c.type);
    TEST_ASSERT_EQUAL_UINT32(2, c.len);
    TEST_ASSERT_EQUAL_UINT8(4, c.data[0]);

    // IEND ends the walk rather than being handed out as one more chunk to process.
    TEST_ASSERT_FALSE(app_art_png_chunk_next(s_stream, s_len, &pos, &c));
}

void test_chunk_walk_points_into_the_caller_s_own_buffer(void) {
    const uint8_t plte[6] = { 9, 8, 7, 6, 5, 4 };
    stream_chunk("PLTE", plte, sizeof(plte));
    size_t pos = 0;
    app_art_png_chunk_t c;
    TEST_ASSERT_TRUE(app_art_png_chunk_next(s_stream, s_len, &pos, &c));
    TEST_ASSERT_TRUE(c.data >= s_stream && c.data < s_stream + s_len);
    TEST_ASSERT_EQUAL_UINT8(9, c.data[0]);
    TEST_ASSERT_EQUAL_UINT8(4, c.data[5]);
}

void test_chunk_walk_refuses_a_payload_that_runs_past_a_cut_short_fetch(void) {
    const uint8_t idat[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
    stream_chunk("IDAT", idat, sizeof(idat));
    size_t pos = 0;
    app_art_png_chunk_t c;
    TEST_ASSERT_FALSE(app_art_png_chunk_next(s_stream, s_len - 5, &pos, &c));
}

void test_chunk_walk_refuses_a_body_whose_signature_is_not_a_png(void) {
    s_stream[1] = 'X';
    stream_chunk("IHDR", NULL, 0);
    size_t pos = 0;
    app_art_png_chunk_t c;
    TEST_ASSERT_FALSE(app_art_png_chunk_next(s_stream, s_len, &pos, &c));
}

// ------------------------------------------------------- filters, pixels, thumbnail --

// A 4x4 RGB8 image whose four rows use filter None, Sub, Up and Paeth in turn — the undo has to
// be right for all of them and has to chain, because Up and Paeth read the row above AFTER it
// was itself reconstructed.
static uint8_t k_rgb4x4_filtered[] = {
    0x00, 0x0A, 0x14, 0x1E, 0xC8, 0x64, 0x32, 0x00, 0x00, 0x00, 0xFF, 0xFF, 0xFF,
    0x01, 0x01, 0x02, 0x03, 0x03, 0x03, 0x03, 0x03, 0x03, 0x03, 0x03, 0x03, 0x03,
    0x02, 0xF9, 0xFE, 0xFD, 0xFC, 0xF5, 0xFA, 0xF9, 0xF8, 0xF1, 0x76, 0x75, 0x74,
    0x04, 0x25, 0x3F, 0x5F, 0xC8, 0xCF, 0x6B, 0x3D, 0xFA, 0x6A, 0xCD, 0x5E, 0xFF,
};
static const uint16_t k_rgb4x4_expected[] = {
    0x08A3, 0xCB26, 0x0000, 0xFFFF,
    0x0000, 0x0020, 0x0041, 0x0841,
    0xF800, 0x07C0, 0x001F, 0x8410,
    0x19EB, 0xCE59, 0x07CC, 0x4ACC,
};

void test_render_undoes_every_filter_type_and_lays_the_pixels_down(void) {
    uint8_t rows[sizeof(k_rgb4x4_filtered)];
    memcpy(rows, k_rgb4x4_filtered, sizeof(rows));
    app_art_png_info_t info = { .w = 4, .h = 4, .bit_depth = 8, .color_type = 2 };
    uint16_t px[16];
    TEST_ASSERT_TRUE(app_art_png_render(rows, sizeof(rows), &info, NULL, 0, px, 4, BG));
    for (unsigned i = 0; i < 16; i++) {
        char msg[32];
        snprintf(msg, sizeof(msg), "pixel %u", i);
        TEST_ASSERT_EQUAL_HEX16_MESSAGE(k_rgb4x4_expected[i], px[i], msg);
    }
}

void test_render_reads_a_grey_source(void) {
    uint8_t rows[] = { 0x00, 0x00, 0x80,
                       0x00, 0xFF, 0x40 };
    app_art_png_info_t info = { .w = 2, .h = 2, .bit_depth = 8, .color_type = 0 };
    uint16_t px[4];
    TEST_ASSERT_TRUE(app_art_png_render(rows, sizeof(rows), &info, NULL, 0, px, 2, BG));
    TEST_ASSERT_EQUAL_HEX16(0x0000, px[0]);
    TEST_ASSERT_EQUAL_HEX16(0x8410, px[1]);
    TEST_ASSERT_EQUAL_HEX16(0xFFFF, px[2]);
    TEST_ASSERT_EQUAL_HEX16(0x4208, px[3]);
}

void test_render_reads_a_palette_source(void) {
    const uint8_t plte[] = { 255, 0, 0, 0, 255, 0, 0, 0, 255 };
    uint8_t rows[] = { 0x00, 0, 1,
                       0x00, 2, 0 };
    app_art_png_info_t info = { .w = 2, .h = 2, .bit_depth = 8, .color_type = 3 };
    uint16_t px[4];
    TEST_ASSERT_TRUE(app_art_png_render(rows, sizeof(rows), &info, plte, sizeof(plte), px, 2, BG));
    TEST_ASSERT_EQUAL_HEX16(0xF800, px[0]);
    TEST_ASSERT_EQUAL_HEX16(0x07E0, px[1]);
    TEST_ASSERT_EQUAL_HEX16(0x001F, px[2]);
    TEST_ASSERT_EQUAL_HEX16(0xF800, px[3]);
}

void test_render_refuses_a_palette_image_that_arrived_without_its_palette(void) {
    uint8_t rows[] = { 0x00, 0, 1, 0x00, 2, 0 };
    app_art_png_info_t info = { .w = 2, .h = 2, .bit_depth = 8, .color_type = 3 };
    uint16_t px[4];
    TEST_ASSERT_FALSE(app_art_png_render(rows, sizeof(rows), &info, NULL, 0, px, 2, BG));
}

void test_render_lays_a_transparent_logo_over_the_art_box_colour(void) {
    // RGBA: opaque white, fully transparent white, half-alpha white, opaque black.
    uint8_t rows[] = { 0x00, 255, 255, 255, 255,  255, 255, 255, 0,
                       0x00, 255, 255, 255, 128,  0, 0, 0, 255 };
    app_art_png_info_t info = { .w = 2, .h = 2, .bit_depth = 8, .color_type = 6 };
    uint16_t px[4];
    TEST_ASSERT_TRUE(app_art_png_render(rows, sizeof(rows), &info, NULL, 0, px, 2, BG));
    TEST_ASSERT_EQUAL_HEX16(0xFFFF, px[0]);                 // alpha 255: the source, untouched
    TEST_ASSERT_EQUAL_HEX16(0x2145, px[1]);                 // alpha 0: KNOB_SKAAL exactly
    TEST_ASSERT_TRUE(px[2] > 0x2145 && px[2] < 0xFFFF);     // half alpha: strictly between
    TEST_ASSERT_EQUAL_HEX16(0x0000, px[3]);                 // opaque black stays black
}

void test_render_downsamples_by_nearest_neighbour(void) {
    // 8x8 grey, pixel value y*16 + x*2; a 2x2 thumbnail reads (0,0), (4,0), (0,4), (4,4).
    uint8_t rows[8 * 9];
    for (unsigned y = 0; y < 8; y++) {
        rows[y * 9] = 0;  // filter None
        for (unsigned x = 0; x < 8; x++) { rows[y * 9 + 1 + x] = (uint8_t)(y * 16 + x * 2); }
    }
    app_art_png_info_t info = { .w = 8, .h = 8, .bit_depth = 8, .color_type = 0 };
    uint16_t px[4];
    TEST_ASSERT_TRUE(app_art_png_render(rows, sizeof(rows), &info, NULL, 0, px, 2, BG));
    TEST_ASSERT_EQUAL_HEX16(0x0000, px[0]);  // value 0
    TEST_ASSERT_EQUAL_HEX16(0x0841, px[1]);  // value 8
    TEST_ASSERT_EQUAL_HEX16(0x4208, px[2]);  // value 64
    TEST_ASSERT_EQUAL_HEX16(0x4A49, px[3]);  // value 72
}

void test_render_refuses_scanlines_that_are_not_the_length_the_header_implies(void) {
    uint8_t rows[sizeof(k_rgb4x4_filtered)];
    memcpy(rows, k_rgb4x4_filtered, sizeof(rows));
    app_art_png_info_t info = { .w = 4, .h = 4, .bit_depth = 8, .color_type = 2 };
    uint16_t px[16];
    TEST_ASSERT_FALSE(app_art_png_render(rows, sizeof(rows) - 1, &info, NULL, 0, px, 4, BG));
}

void test_render_refuses_what_the_gate_would_have_refused(void) {
    uint8_t rows[8] = { 0 };
    app_art_png_info_t deep = { .w = 1, .h = 1, .bit_depth = 16, .color_type = 6 };
    uint16_t px[1];
    TEST_ASSERT_FALSE(app_art_png_render(rows, sizeof(rows), &deep, NULL, 0, px, 1, BG));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_chunk_walk_reports_every_chunk_in_order_and_stops_at_iend);
    RUN_TEST(test_chunk_walk_points_into_the_caller_s_own_buffer);
    RUN_TEST(test_chunk_walk_refuses_a_payload_that_runs_past_a_cut_short_fetch);
    RUN_TEST(test_chunk_walk_refuses_a_body_whose_signature_is_not_a_png);
    RUN_TEST(test_render_undoes_every_filter_type_and_lays_the_pixels_down);
    RUN_TEST(test_render_reads_a_grey_source);
    RUN_TEST(test_render_reads_a_palette_source);
    RUN_TEST(test_render_refuses_a_palette_image_that_arrived_without_its_palette);
    RUN_TEST(test_render_lays_a_transparent_logo_over_the_art_box_colour);
    RUN_TEST(test_render_downsamples_by_nearest_neighbour);
    RUN_TEST(test_render_refuses_scanlines_that_are_not_the_length_the_header_implies);
    RUN_TEST(test_render_refuses_what_the_gate_would_have_refused);
    return UNITY_END();
}
