// Host unit tests for app_art_format (components/app/app_art_format.c): which decoder an art
// body belongs to, read from its own magic bytes; the PNG header's declared size; and whether
// that size may be decoded at all. No LVGL, no ESP-IDF — the bytes are the whole input.
#include <string.h>
#include "unity.h"
#include "app_art_format.h"

// The first 33 bytes of a station logo served as PNG, the art of a radio favorite:
// signature + IHDR, 145x145, 8-bit RGBA, not interlaced. This is the image that fetched
// fine and then died silently in TJpgDec.
static const uint8_t k_station_png[] = {
    0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A,
    0x00, 0x00, 0x00, 0x0D, 'I',  'H',  'D',  'R',
    0x00, 0x00, 0x00, 0x91, 0x00, 0x00, 0x00, 0x91,
    0x08, 0x06, 0x00, 0x00, 0x00, 0xC3, 0xD8, 0x5A, 0x23,
};

// A JPEG body's first bytes: SOI + APP0/JFIF, what every working art fetch has returned so far.
static const uint8_t k_jpeg[] = { 0xFF, 0xD8, 0xFF, 0xE0, 0x00, 0x10, 'J', 'F', 'I', 'F' };

// RIFF....WEBP — the format the owner expects next. Today it must sniff as UNKNOWN (and so
// fall back to the glyph), never be mistaken for one of the two decoders that exist.
static const uint8_t k_webp[] = { 'R', 'I', 'F', 'F', 0x1A, 0x00, 0x00, 0x00, 'W', 'E', 'B', 'P' };

void setUp(void) {}
void tearDown(void) {}

void test_sniff_names_jpeg_from_its_soi_marker(void) {
    TEST_ASSERT_EQUAL(APP_ART_FORMAT_JPEG, app_art_format_sniff(k_jpeg, sizeof(k_jpeg)));
}

void test_sniff_names_png_from_the_real_station_logo(void) {
    TEST_ASSERT_EQUAL(APP_ART_FORMAT_PNG, app_art_format_sniff(k_station_png, sizeof(k_station_png)));
}

void test_sniff_rejects_an_error_page_and_an_empty_body(void) {
    const char *html = "<!DOCTYPE html><title>404</title>";
    TEST_ASSERT_EQUAL(APP_ART_FORMAT_UNKNOWN, app_art_format_sniff((const uint8_t *)html, strlen(html)));
    TEST_ASSERT_EQUAL(APP_ART_FORMAT_UNKNOWN, app_art_format_sniff(k_station_png, 0));
    TEST_ASSERT_EQUAL(APP_ART_FORMAT_UNKNOWN, app_art_format_sniff(NULL, 8));
}

void test_sniff_needs_the_whole_magic_not_a_truncated_prefix(void) {
    TEST_ASSERT_EQUAL(APP_ART_FORMAT_UNKNOWN, app_art_format_sniff(k_station_png, 4));
    TEST_ASSERT_EQUAL(APP_ART_FORMAT_UNKNOWN, app_art_format_sniff(k_jpeg, 2));
}

void test_sniff_does_not_claim_a_webp_body_yet(void) {
    TEST_ASSERT_EQUAL(APP_ART_FORMAT_UNKNOWN, app_art_format_sniff(k_webp, sizeof(k_webp)));
}

void test_png_header_reads_the_station_logos_own_size(void) {
    app_art_png_info_t info;
    TEST_ASSERT_TRUE(app_art_png_header(k_station_png, sizeof(k_station_png), &info));
    TEST_ASSERT_EQUAL_UINT32(145, info.w);
    TEST_ASSERT_EQUAL_UINT32(145, info.h);
    TEST_ASSERT_EQUAL_UINT8(8, info.bit_depth);
    TEST_ASSERT_EQUAL_UINT8(6, info.color_type);
    TEST_ASSERT_FALSE(info.interlaced);
}

void test_png_header_rejects_a_body_that_is_not_a_png(void) {
    app_art_png_info_t info;
    TEST_ASSERT_FALSE(app_art_png_header(k_jpeg, sizeof(k_jpeg), &info));
}

void test_png_header_rejects_a_fetch_cut_short_before_ihdr_is_whole(void) {
    app_art_png_info_t info;
    TEST_ASSERT_FALSE(app_art_png_header(k_station_png, 20, &info));
}

void test_png_header_rejects_a_first_chunk_that_is_not_ihdr(void) {
    uint8_t bad[sizeof(k_station_png)];
    memcpy(bad, k_station_png, sizeof(bad));
    bad[12] = 'I'; bad[13] = 'E'; bad[14] = 'N'; bad[15] = 'D';
    app_art_png_info_t info;
    TEST_ASSERT_FALSE(app_art_png_header(bad, sizeof(bad), &info));
}

void test_png_header_rejects_a_zero_side_and_an_absurd_one(void) {
    uint8_t z[sizeof(k_station_png)];
    memcpy(z, k_station_png, sizeof(z));
    z[20] = z[21] = z[22] = z[23] = 0;  // height 0
    app_art_png_info_t info;
    TEST_ASSERT_FALSE(app_art_png_header(z, sizeof(z), &info));

    uint8_t big[sizeof(k_station_png)];
    memcpy(big, k_station_png, sizeof(big));
    big[16] = 0x00; big[17] = 0x01; big[18] = 0x00; big[19] = 0x00;  // width 65536
    TEST_ASSERT_FALSE(app_art_png_header(big, sizeof(big), &info));
}

void test_png_header_rejects_a_bit_depth_its_colour_type_cannot_carry(void) {
    uint8_t bad[sizeof(k_station_png)];
    memcpy(bad, k_station_png, sizeof(bad));
    bad[24] = 4;  // 4-bit RGBA is not a PNG that exists
    app_art_png_info_t info;
    TEST_ASSERT_FALSE(app_art_png_header(bad, sizeof(bad), &info));
}

void test_decode_bytes_is_the_rgba_source_unpacked_once(void) {
    // 145 rows of a filter byte plus 145 RGBA pixels: 145 * (1 + 580).
    app_art_png_info_t info = { .w = 145, .h = 145, .bit_depth = 8, .color_type = 6 };
    TEST_ASSERT_EQUAL_UINT32(145u * 581u, app_art_png_decode_bytes(&info));
}

void test_decode_bytes_follows_the_sources_own_channel_count(void) {
    // RGB8 is three bytes a pixel, not four: 100 rows of (1 + 300). No second frame is charged,
    // because the thumbnail is written straight out of these rows.
    app_art_png_info_t rgb = { .w = 100, .h = 100, .bit_depth = 8, .color_type = 2 };
    TEST_ASSERT_EQUAL_UINT32(100u * 301u, app_art_png_decode_bytes(&rgb));
    // Palette: one index byte a pixel.
    app_art_png_info_t pal = { .w = 100, .h = 100, .bit_depth = 8, .color_type = 3 };
    TEST_ASSERT_EQUAL_UINT32(100u * 101u, app_art_png_decode_bytes(&pal));
}

void test_supported_covers_the_station_logo_and_refuses_what_has_no_decoder(void) {
    app_art_png_info_t info;
    TEST_ASSERT_TRUE(app_art_png_header(k_station_png, sizeof(k_station_png), &info));
    TEST_ASSERT_TRUE(app_art_png_supported(&info));

    app_art_png_info_t deep = info;
    deep.bit_depth = 16;
    TEST_ASSERT_FALSE(app_art_png_supported(&deep));

    app_art_png_info_t adam7 = info;
    adam7.interlaced = true;
    TEST_ASSERT_FALSE(app_art_png_supported(&adam7));
}

void test_the_station_logo_is_well_within_budget(void) {
    app_art_png_info_t info;
    TEST_ASSERT_TRUE(app_art_png_header(k_station_png, sizeof(k_station_png), &info));
    TEST_ASSERT_TRUE(app_art_png_within_budget(&info));
    TEST_ASSERT_TRUE(app_art_png_decode_bytes(&info) < APP_ART_DECODE_BUDGET_BYTES / 16);
}

void test_a_full_size_cover_is_refused_rather_than_attempted(void) {
    app_art_png_info_t huge = { .w = 1500, .h = 1500, .bit_depth = 8, .color_type = 6 };
    TEST_ASSERT_FALSE(app_art_png_within_budget(&huge));
    TEST_ASSERT_TRUE(app_art_png_decode_bytes(&huge) > 4u * APP_ART_DECODE_BUDGET_BYTES);
}

void test_the_budget_edge_is_exactly_where_the_arithmetic_puts_it(void) {
    // RGBA8 costs h * (1 + 4w): 723 square is 2,091,639 B, 724 square is 2,097,428 B — the
    // first inside 2 MiB, the second not.
    app_art_png_info_t ok = { .w = 723, .h = 723, .bit_depth = 8, .color_type = 6 };
    app_art_png_info_t over = { .w = 724, .h = 724, .bit_depth = 8, .color_type = 6 };
    TEST_ASSERT_TRUE(app_art_png_within_budget(&ok));
    TEST_ASSERT_FALSE(app_art_png_within_budget(&over));
}

void test_a_600_square_cover_still_fits(void) {
    app_art_png_info_t cover = { .w = 600, .h = 600, .bit_depth = 8, .color_type = 6 };
    TEST_ASSERT_TRUE(app_art_png_within_budget(&cover));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_sniff_names_jpeg_from_its_soi_marker);
    RUN_TEST(test_sniff_names_png_from_the_real_station_logo);
    RUN_TEST(test_sniff_rejects_an_error_page_and_an_empty_body);
    RUN_TEST(test_sniff_needs_the_whole_magic_not_a_truncated_prefix);
    RUN_TEST(test_sniff_does_not_claim_a_webp_body_yet);
    RUN_TEST(test_png_header_reads_the_station_logos_own_size);
    RUN_TEST(test_png_header_rejects_a_body_that_is_not_a_png);
    RUN_TEST(test_png_header_rejects_a_fetch_cut_short_before_ihdr_is_whole);
    RUN_TEST(test_png_header_rejects_a_first_chunk_that_is_not_ihdr);
    RUN_TEST(test_png_header_rejects_a_zero_side_and_an_absurd_one);
    RUN_TEST(test_png_header_rejects_a_bit_depth_its_colour_type_cannot_carry);
    RUN_TEST(test_decode_bytes_is_the_rgba_source_unpacked_once);
    RUN_TEST(test_decode_bytes_follows_the_sources_own_channel_count);
    RUN_TEST(test_supported_covers_the_station_logo_and_refuses_what_has_no_decoder);
    RUN_TEST(test_the_station_logo_is_well_within_budget);
    RUN_TEST(test_a_full_size_cover_is_refused_rather_than_attempted);
    RUN_TEST(test_the_budget_edge_is_exactly_where_the_arithmetic_puts_it);
    RUN_TEST(test_a_600_square_cover_still_fits);
    return UNITY_END();
}
