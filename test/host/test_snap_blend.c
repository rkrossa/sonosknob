// Host unit tests for the "snap" command's per-pixel compositor (components/testctl/snap_blend.c):
// opaque top replaces the base, fully transparent top leaves the base untouched, and a half-alpha
// top mixes strictly between the two.
#include "unity.h"
#include "snap_blend.h"

void setUp(void) {}
void tearDown(void) {}

// RGB565: 5 bits red, 6 green, 5 blue.
#define RGB565(r, g, b) (uint16_t)(((r) << 11) | ((g) << 5) | (b))

void test_opaque_top_replaces_base(void) {
    uint16_t base = RGB565(0, 0, 31);   // pure blue
    uint16_t out = snap_blend_pixel(base, 255, 0, 0, 255);  // opaque red
    TEST_ASSERT_EQUAL_HEX16(RGB565(31, 0, 0), out);
}

void test_fully_transparent_top_leaves_base(void) {
    uint16_t base = RGB565(12, 40, 9);
    uint16_t out = snap_blend_pixel(base, 255, 255, 255, 0);  // alpha 0, any colour
    TEST_ASSERT_EQUAL_HEX16(base, out);
}

void test_half_alpha_mixes_strictly_between(void) {
    uint16_t base = RGB565(0, 0, 0);     // black
    uint16_t out = snap_blend_pixel(base, 255, 255, 255, 128);  // half-alpha white
    uint8_t r = (out >> 11) & 0x1F, g = (out >> 5) & 0x3F, b = out & 0x1F;
    TEST_ASSERT_TRUE(r > 0 && r < 31);
    TEST_ASSERT_TRUE(g > 0 && g < 63);
    TEST_ASSERT_TRUE(b > 0 && b < 31);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_opaque_top_replaces_base);
    RUN_TEST(test_fully_transparent_top_leaves_base);
    RUN_TEST(test_half_alpha_mixes_strictly_between);
    return UNITY_END();
}
