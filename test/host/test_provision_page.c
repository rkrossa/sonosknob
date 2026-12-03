// Host unit tests for provision_page_pure.c — escaping (the trust boundary: an SSID is
// attacker-controlled text reaching a browser, and now also a URL on its way to step two), the
// two-step interaction (list -> per-network password view), lock/unlock icons, hidden-network
// flow, bounds. Pure C.
#include "unity.h"
#include "provision_page_pure.h"
#include "provision_form_pure.h"
#include <string.h>

void setUp(void) {}
void tearDown(void) {}

static provision_net_t net_bn(const char *ssid, int8_t rssi, bool secure, provision_band_t band) {
    provision_net_t n = {0};
    snprintf(n.ssid, sizeof(n.ssid), "%s", ssid);
    n.rssi = rssi;
    n.secure = secure;
    n.band = band;
    return n;
}

static provision_net_t net_at(const char *ssid, int8_t rssi, bool secure) {
    return net_bn(ssid, rssi, secure, PROVISION_BAND_2_4GHZ);
}

// ── provision_html_escape ─────────────────────────────────────────────────────

void test_escape_passes_plain_text(void) {
    char out[32];
    size_t len = provision_html_escape("Home Wifi", out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("Home Wifi", out);
    TEST_ASSERT_EQUAL(strlen("Home Wifi"), len);
}

void test_escape_every_special_char(void) {
    char out[64];
    provision_html_escape("<script>&\"'</script>", out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("&lt;script&gt;&amp;&quot;&#39;&lt;/script&gt;", out);
}

void test_escape_truncates_without_overflow(void) {
    char out[6];
    size_t len = provision_html_escape("<b>", out, sizeof(out));   // "&lt;b&gt;" is 9 chars
    TEST_ASSERT_LESS_OR_EQUAL(sizeof(out) - 1, len);
    TEST_ASSERT_EQUAL('\0', out[sizeof(out) - 1]);
}

// ── provision_page_render: the list (step one) ────────────────────────────────

void test_page_opens_with_radio_limits_heading(void) {
    char out[4096];
    provision_net_t nets[] = { net_at("Home", -50, true) };
    provision_page_render(nets, 1, out, sizeof(out));
    TEST_ASSERT_NOT_NULL(strstr(out, "Supported: Wi-Fi 4 (802.11 b/g/n), 2.4 GHz"));
}

void test_page_escapes_a_malicious_ssid(void) {
    char out[4096];
    provision_net_t nets[] = { net_at("<img src=x onerror=alert(1)>", -50, true) };
    provision_page_render(nets, 1, out, sizeof(out));
    TEST_ASSERT_NULL(strstr(out, "<img"));             // never unescaped in the output
    TEST_ASSERT_NOT_NULL(strstr(out, "&lt;img"));       // present, escaped
}

void test_page_lists_networks_strongest_first_order(void) {
    char out[4096];
    provision_net_t nets[] = {
        net_at("Strong", -40, true),
        net_at("Weak", -80, false),
    };
    provision_page_render(nets, 2, out, sizeof(out));
    const char *p_strong = strstr(out, "Strong");
    const char *p_weak = strstr(out, "Weak");
    TEST_ASSERT_NOT_NULL(p_strong);
    TEST_ASSERT_NOT_NULL(p_weak);
    TEST_ASSERT_TRUE(p_strong < p_weak);
}

void test_page_shows_band_label(void) {
    char out[4096];
    provision_net_t nets[] = {
        net_bn("TwoFour", -50, true, PROVISION_BAND_2_4GHZ),
        net_bn("Five", -50, true, PROVISION_BAND_5GHZ),
    };
    provision_page_render(nets, 2, out, sizeof(out));
    TEST_ASSERT_NOT_NULL(strstr(out, "2.4 GHz"));
    TEST_ASSERT_NOT_NULL(strstr(out, "5 GHz"));
}

void test_page_row_never_contains_a_password_field(void) {
    // Step one's row is name, band, lock icon — nothing else. The password field moved to step
    // two; it must never reappear inline, locked or open.
    char out[4096];
    provision_net_t nets[] = {
        net_at("Open", -50, false),
        net_at("Locked", -50, true),
    };
    provision_page_render(nets, 2, out, sizeof(out));
    TEST_ASSERT_NULL(strstr(out, "<input type=password"));
}

void test_page_never_renders_a_lock_emoji(void) {
    // Lock state must be an inline SVG/CSS icon, never an emoji glyph (renders differently per
    // phone). U+1F512 LOCK, encoded UTF-8, must never appear.
    char out[4096];
    provision_net_t nets[] = { net_at("Home", -50, true) };
    provision_page_render(nets, 1, out, sizeof(out));
    TEST_ASSERT_NULL(strstr(out, "\xF0\x9F\x94\x92"));
}

void test_page_locked_row_links_to_join_view(void) {
    char out[4096];
    provision_net_t nets[] = { net_at("Home", -60, true) };
    provision_page_render(nets, 1, out, sizeof(out));
    TEST_ASSERT_NOT_NULL(strstr(out, "href=\"/join?ssid=Home\""));
    TEST_ASSERT_NULL(strstr(out, "action=/join>"));   // no inline form for a locked row
}

void test_page_open_row_posts_directly_no_second_step(void) {
    char out[4096];
    provision_net_t nets[] = { net_at("Cafe", -60, false) };
    provision_page_render(nets, 1, out, sizeof(out));
    TEST_ASSERT_NOT_NULL(strstr(out, "method=post action=/join"));
    TEST_ASSERT_NOT_NULL(strstr(out, "name=ssid value=\"Cafe\""));
    TEST_ASSERT_NULL(strstr(out, "href=\"/join?ssid=Cafe\""));
}

void test_page_open_row_goes_busy_on_submit_same_as_the_step_two_views(void) {
    // Fault 3: an open row's whole row IS the control (one tap posts straight to /join) — the
    // same double-tap/no-feedback gap the step-two views already closed with busy(this). Give
    // the open row the same treatment: its form goes busy on submit, and the shared busy() the
    // tap disables against is on the page.
    char out[4096];
    provision_net_t nets[] = { net_at("Cafe", -60, false) };
    provision_page_render(nets, 1, out, sizeof(out));
    TEST_ASSERT_NOT_NULL(strstr(out, "method=post action=/join onsubmit=\"return busy(this)\""));
    TEST_ASSERT_NOT_NULL(strstr(out, "function busy("));
}

void test_page_open_row_escapes_ssid_in_attribute_context(void) {
    // A value-only HTML injection: without escaping, this breaks out of value="..." on the open
    // row's own hidden ssid field and adds a live event-handler attribute to the <input>.
    char out[4096];
    provision_net_t nets[] = { net_at("x\" onmouseover=\"alert(1)", -50, false) };
    provision_page_render(nets, 1, out, sizeof(out));
    TEST_ASSERT_NULL(strstr(out, "\" onmouseover=\""));
    TEST_ASSERT_NOT_NULL(strstr(out, "&quot; onmouseover=&quot;"));
}

void test_page_locked_and_open_rows_use_different_icons(void) {
    char out[4096];
    provision_net_t nets[] = {
        net_at("Open", -50, false),
        net_at("Locked", -50, true),
    };
    provision_page_render(nets, 2, out, sizeof(out));
    const char *open_row = strstr(out, "<li>");
    const char *open_row_end = strstr(open_row, "</li>");
    const char *locked_row = strstr(open_row_end, "<li>");
    const char *locked_row_end = strstr(locked_row, "</li>");
    TEST_ASSERT_NOT_NULL(open_row);
    TEST_ASSERT_NOT_NULL(locked_row);
    const char *lock_icon_marker = "rx=2/><path d=\"M7 11V7a5 5 0 0 1 10 0v4\"";
    // Each row carries exactly one of the two icon markers (distinct path data), never both —
    // bounded to each row's own <li>...</li> span, not the rest of the document.
    const char *open_lock = strstr(open_row, lock_icon_marker);
    const char *locked_lock = strstr(locked_row, lock_icon_marker);
    TEST_ASSERT_TRUE(open_lock == NULL || open_lock > open_row_end);
    TEST_ASSERT_TRUE(locked_lock != NULL && locked_lock < locked_row_end);
}

// Guards against a future agent quietly swapping the vendored Lucide icons (lock, lock-open,
// eye, eye-off — see components/net/include/provision_icons.h) back for hand-drawn SVG paths.
// Each expected string below is copied independently from Lucide's own upstream svg files
// (lucide-icons/lucide, main branch, retrieved 2026-11-25), not from provision_icons.h itself,
// so a change to the header that drifts from upstream — hand-redrawn or otherwise — fails here.

void test_page_locked_row_uses_vendored_lucide_lock_icon(void) {
    char out[4096];
    provision_net_t nets[] = { net_at("Home", -50, true) };
    provision_page_render(nets, 1, out, sizeof(out));
    TEST_ASSERT_NOT_NULL(strstr(out, "<rect x=3 y=11 width=18 height=11 rx=2/>"));
    TEST_ASSERT_NOT_NULL(strstr(out, "M7 11V7a5 5 0 0 1 10 0v4"));   // Lucide "lock"
    TEST_ASSERT_NULL(strstr(out, "M8 11V8a4 4 0 0 1 8 0v3"));         // the old hand-drawn lock
}

void test_open_row_uses_vendored_lucide_lock_open_icon(void) {
    char out[4096];
    provision_net_t nets[] = { net_at("Cafe", -50, false) };
    provision_page_render(nets, 1, out, sizeof(out));
    TEST_ASSERT_NOT_NULL(strstr(out, "M7 11V7a5 5 0 0 1 9.9-1"));     // Lucide "lock-open"
    TEST_ASSERT_NULL(strstr(out, "M8 11V8a4 4 0 0 1 7.5-2.2"));       // the old hand-drawn open lock
}

void test_join_view_uses_vendored_lucide_eye_icon(void) {
    char out[4096];
    provision_join_view_render("Home", out, sizeof(out));
    // Lucide "eye": the iris circle plus the lid path, never the old single hand-drawn lid arc.
    TEST_ASSERT_NOT_NULL(strstr(out, "10.75 10.75 0 0 1 19.876 0"));
    TEST_ASSERT_NOT_NULL(strstr(out, "<circle cx=12 cy=12 r=3/>"));
    TEST_ASSERT_NULL(strstr(out, "M1 12s4-7 11-7 11 7 11 7-4 7-11 7-11-7-11-7z"));
}

void test_join_view_eye_icon_is_byte_identical_before_and_after_toggle(void) {
    // The first-paint button icon and the script's `var EYE=` value must be the same vendored
    // markup, not two hand-kept-in-sync copies — one definition, read twice.
    char out[4096];
    provision_join_view_render("Home", out, sizeof(out));
    const char *eye_svg =
        "<svg class=ic viewBox=\"0 0 24 24\" aria-hidden=true>"
        "<path d=\"M2.062 12.348a1 1 0 0 1 0-.696 10.75 10.75 0 0 1 19.876 0 "
        "1 1 0 0 1 0 .696 10.75 10.75 0 0 1-19.876 0\"/><circle cx=12 cy=12 r=3/></svg>";
    const char *first = strstr(out, eye_svg);
    TEST_ASSERT_NOT_NULL(first);
    const char *second = strstr(first + 1, eye_svg);
    TEST_ASSERT_NOT_NULL(second);
}

void test_join_view_uses_vendored_lucide_eye_off_icon_in_toggle_script(void) {
    char out[4096];
    provision_join_view_render("Home", out, sizeof(out));
    const char *script = strstr(out, "var EYEOFF=");
    TEST_ASSERT_NOT_NULL(script);
    // Lucide "eye-off": four separate paths (lid, pupil-slash, lower lid, diagonal strike),
    // never the old single-path circle+diagonal hand-drawn glyph.
    TEST_ASSERT_NOT_NULL(strstr(script, "M14.084 14.158a3 3 0 0 1-4.242-4.242"));
    TEST_ASSERT_NOT_NULL(strstr(script, "m2 2 20 20"));
    TEST_ASSERT_NULL(strstr(script, "M3 3l18 18"));   // the old hand-drawn strike line
}

void test_page_ssid_url_escaped_in_href(void) {
    char out[4096];
    provision_net_t nets[] = { net_at("a&b=c\"d<e f", -50, true) };
    provision_page_render(nets, 1, out, sizeof(out));
    TEST_ASSERT_NOT_NULL(strstr(out, "href=\"/join?ssid=a%26b%3Dc%22d%3Ce%20f\""));
    TEST_ASSERT_NULL(strstr(out, "href=\"/join?ssid=a&b"));   // never a raw '&' splitting the query
}

void test_page_ssid_with_every_special_char_survives_the_whole_two_step_path(void) {
    // The brief's own test SSID: &, =, ", <, a percent sign and a space — through list row ->
    // href -> query-string round trip (what provision.c's join_get does on real hardware) ->
    // step two's HTML-escaped display, each a hop where this exact byte sequence could break out.
    const char *ssid = "a&b=c\"d<e 100%";
    char out[4096];
    provision_net_t nets[] = { net_at(ssid, -50, true) };
    provision_page_render(nets, 1, out, sizeof(out));

    const char *href = strstr(out, "href=\"/join?ssid=");
    TEST_ASSERT_NOT_NULL(href);
    href += strlen("href=\"/join?ssid=");
    const char *href_end = strchr(href, '"');
    TEST_ASSERT_NOT_NULL(href_end);
    char query[128];
    snprintf(query, sizeof(query), "ssid=%.*s", (int)(href_end - href), href);

    // The query string a phone's address bar would actually send: no raw '&'/'='/'"'/'<'/' '/'%'
    // splitting it, every reserved byte percent-encoded.
    TEST_ASSERT_NULL(strchr(query + 5, '&'));
    TEST_ASSERT_NULL(strchr(query + 5, '"'));
    TEST_ASSERT_NULL(strchr(query + 5, '<'));
    TEST_ASSERT_NULL(strchr(query + 5, ' '));

    provision_form_t f = provision_form_parse(query, strlen(query));
    TEST_ASSERT_TRUE(f.ok);
    TEST_ASSERT_EQUAL_STRING(ssid, f.ssid);   // recovered byte-for-byte from the query

    char view[4096];   // 2048 was enough before the wifi/back-link icons grew the page
    provision_join_view_render(f.ssid, view, sizeof(view));
    TEST_ASSERT_NULL(strstr(view, "a&b=c\"d<e"));         // never unescaped in the HTML
    TEST_ASSERT_NOT_NULL(strstr(view, "a&amp;b=c&quot;d&lt;e 100%"));   // present, HTML-escaped
}

void test_page_render_never_overflows(void) {
    char out[64];   // far smaller than a real page
    provision_net_t nets[] = { net_at("SomeNetworkName", -50, true) };
    size_t len = provision_page_render(nets, 1, out, sizeof(out));
    TEST_ASSERT_LESS_OR_EQUAL(sizeof(out) - 1, len);
    TEST_ASSERT_EQUAL('\0', out[sizeof(out) - 1]);
}

void test_page_with_no_networks_still_renders_heading(void) {
    char out[4096];
    provision_page_render(NULL, 0, out, sizeof(out));
    TEST_ASSERT_NOT_NULL(strstr(out, "Supported: Wi-Fi 4 (802.11 b/g/n), 2.4 GHz"));
}

// ── provision_page_render: hidden-network row (links out to its own step-one view) ────────────

void test_page_has_no_text_input_anywhere(void) {
    // Fault 1: the list page must have nothing a browser could choose to focus/scroll to on
    // load. The hidden-network picker moved to its own view (provision_hidden_form_view_render);
    // this page has zero text inputs left.
    char out[4096];
    provision_net_t nets[] = { net_at("Home", -60, true) };
    provision_page_render(nets, 1, out, sizeof(out));
    TEST_ASSERT_NULL(strstr(out, "<input type=text"));
    TEST_ASSERT_NULL(strstr(out, "<input type=radio"));
}

void test_page_hidden_network_row_at_the_end_links_to_its_own_view(void) {
    char out[4096];
    provision_net_t nets[] = { net_at("Home", -60, true) };
    provision_page_render(nets, 1, out, sizeof(out));
    const char *list_end = strstr(out, "</ul>");
    const char *hidden = strstr(out, "href=\"/join-hidden\"");
    TEST_ASSERT_NOT_NULL(list_end);
    TEST_ASSERT_NOT_NULL(hidden);
    TEST_ASSERT_TRUE(hidden < list_end);   // inside the <ul>, a row like any other
}

void test_page_hidden_network_row_is_shaped_like_other_rows(void) {
    char out[4096];
    provision_page_render(NULL, 0, out, sizeof(out));
    TEST_ASSERT_NOT_NULL(strstr(out, "<li><a class=row href=\"/join-hidden\">"));
}

void test_hidden_network_row_has_a_wifi_icon(void) {
    // The row previously carried no icon at all — now a row like any other.
    char out[4096];
    provision_page_render(NULL, 0, out, sizeof(out));
    const char *row = strstr(out, "href=\"/join-hidden\"");
    TEST_ASSERT_NOT_NULL(row);
    const char *row_end = strstr(row, "</li>");
    TEST_ASSERT_NOT_NULL(row_end);
    const char *wifi = strstr(row, "M2 8.82a15 15 0 0 1 20 0");   // Lucide "wifi"
    TEST_ASSERT_TRUE(wifi != NULL && wifi < row_end);
}

// Independently copied from Lucide's own upstream icons/wifi.svg (not from provision_icons.h),
// so a future hand-redraw of the vendored glyph fails here.
void test_hidden_network_row_wifi_icon_is_vendored_lucide(void) {
    char out[4096];
    provision_page_render(NULL, 0, out, sizeof(out));
    TEST_ASSERT_NOT_NULL(strstr(out, "M12 20h.01"));
    TEST_ASSERT_NOT_NULL(strstr(out, "M2 8.82a15 15 0 0 1 20 0"));
    TEST_ASSERT_NOT_NULL(strstr(out, "M5 12.859a10 10 0 0 1 14 0"));
    TEST_ASSERT_NOT_NULL(strstr(out, "M8.5 16.429a5 5 0 0 1 7 0"));
}

// ── provision_hidden_form_view_render: step one of the hidden-network sub-flow, its own page ──

void test_hidden_form_view_has_no_password_field(void) {
    char out[4096];
    provision_hidden_form_view_render(out, sizeof(out));
    TEST_ASSERT_NULL(strstr(out, "<input type=password"));
}

void test_hidden_form_view_submits_via_get_to_step_two(void) {
    char out[4096];
    provision_hidden_form_view_render(out, sizeof(out));
    TEST_ASSERT_NOT_NULL(strstr(out, "method=get action=/join-hidden"));
}

void test_hidden_form_view_offers_ssid_and_security_type(void) {
    char out[4096];
    provision_hidden_form_view_render(out, sizeof(out));
    TEST_ASSERT_NOT_NULL(strstr(out, "type=text name=ssid"));
    TEST_ASSERT_NOT_NULL(strstr(out, "name=sec"));
}

void test_hidden_form_view_never_overflows(void) {
    char out[64];
    size_t len = provision_hidden_form_view_render(out, sizeof(out));
    TEST_ASSERT_LESS_OR_EQUAL(sizeof(out) - 1, len);
    TEST_ASSERT_EQUAL('\0', out[sizeof(out) - 1]);
}

// ── provision_join_view_render: step two for a listed, secured network ────────────────────────

void test_join_view_names_the_network(void) {
    char out[4096];
    provision_join_view_render("Home", out, sizeof(out));
    TEST_ASSERT_NOT_NULL(strstr(out, "Home"));
}

void test_join_view_has_password_field_and_join_button(void) {
    char out[4096];
    provision_join_view_render("Home", out, sizeof(out));
    TEST_ASSERT_NOT_NULL(strstr(out, "<input type=password"));
    TEST_ASSERT_NOT_NULL(strstr(out, "method=post action=/join"));
    TEST_ASSERT_NOT_NULL(strstr(out, "class=join"));
}

void test_join_view_carries_ssid_in_hidden_field(void) {
    char out[4096];
    provision_join_view_render("Home", out, sizeof(out));
    TEST_ASSERT_NOT_NULL(strstr(out, "type=hidden name=ssid value=\"Home\""));
}

void test_join_view_escapes_a_malicious_ssid(void) {
    char out[4096];
    provision_join_view_render("<script>alert(1)</script>", out, sizeof(out));
    TEST_ASSERT_NULL(strstr(out, "<script>alert"));
    TEST_ASSERT_NOT_NULL(strstr(out, "&lt;script&gt;"));
}

void test_join_view_password_field_disables_ios_autocapitalize(void) {
    char out[4096];
    provision_join_view_render("Home", out, sizeof(out));
    TEST_ASSERT_NOT_NULL(strstr(out, "autocapitalize=off"));
    TEST_ASSERT_NOT_NULL(strstr(out, "autocorrect=off"));
    TEST_ASSERT_NOT_NULL(strstr(out, "spellcheck=false"));
}

void test_join_view_defines_the_shared_show_hide_toggle_once(void) {
    char out[4096];
    provision_join_view_render("Home", out, sizeof(out));
    const char *fn = strstr(out, "function tgl(");
    TEST_ASSERT_NOT_NULL(fn);
    TEST_ASSERT_NULL(strstr(fn + 1, "function tgl("));
    TEST_ASSERT_NOT_NULL(strstr(out, "onclick=tgl(this)"));
}

void test_join_view_show_hide_is_an_icon_not_text(void) {
    // Fault 2: the Show/Hide control must be an icon (inline SVG, currentColor), never the words
    // "Show"/"Hide" as visible button text.
    char out[4096];
    provision_join_view_render("Home", out, sizeof(out));
    const char *btn = strstr(out, "class=tgl");
    TEST_ASSERT_NOT_NULL(btn);
    const char *btn_close = strstr(btn, "</button>");
    TEST_ASSERT_NOT_NULL(btn_close);
    TEST_ASSERT_NULL(strstr(btn, ">Show<"));
    TEST_ASSERT_NULL(strstr(btn, ">Hide<"));
    const char *svg = strstr(btn, "<svg class=ic");
    TEST_ASSERT_TRUE(svg != NULL && svg < btn_close);
}

void test_join_view_show_hide_button_has_aria_label(void) {
    // An icon-only button is invisible to a screen reader without one.
    char out[4096];
    provision_join_view_render("Home", out, sizeof(out));
    const char *btn = strstr(out, "class=tgl");
    TEST_ASSERT_NOT_NULL(btn);
    TEST_ASSERT_NOT_NULL(strstr(btn, "aria-label=\"Show password\""));
}

void test_join_view_has_back_link_to_root(void) {
    // A captive-portal WebView's back gesture is not obvious; the step-two view needs a real
    // link out, not a JS history call (unreliable in a CNA WebView, can leave the sheet stuck).
    char out[4096];
    provision_join_view_render("Home", out, sizeof(out));
    TEST_ASSERT_NOT_NULL(strstr(out, "<a class=back href=\"/\" aria-label=\"Back\">"));
    TEST_ASSERT_NULL(strstr(out, "history.back"));
}

// Independently copied from Lucide's own upstream icons/chevron-left.svg (not from
// provision_icons.h), so a future hand-redraw of the vendored glyph fails here.
void test_join_view_back_link_uses_vendored_chevron_left_icon(void) {
    char out[4096];
    provision_join_view_render("Home", out, sizeof(out));
    const char *back = strstr(out, "class=back");
    TEST_ASSERT_NOT_NULL(back);
    TEST_ASSERT_NOT_NULL(strstr(back, "m15 18-6-6 6-6"));
}

void test_back_link_has_square_56px_tap_target(void) {
    char out[4096];
    provision_join_view_render("Home", out, sizeof(out));
    const char *rule = strstr(out, "a.back{");
    TEST_ASSERT_NOT_NULL(rule);
    const char *rule_end = strchr(rule, '}');
    TEST_ASSERT_NOT_NULL(rule_end);
    TEST_ASSERT_TRUE(strstr(rule, "width:56px") < rule_end);
    TEST_ASSERT_TRUE(strstr(rule, "height:56px") < rule_end);
}

void test_join_view_never_overflows(void) {
    char out[64];
    size_t len = provision_join_view_render("SomeNetworkName", out, sizeof(out));
    TEST_ASSERT_LESS_OR_EQUAL(sizeof(out) - 1, len);
    TEST_ASSERT_EQUAL('\0', out[sizeof(out) - 1]);
}

// ── provision_hidden_join_view_render: step two of the hidden-network sub-flow ────────────────

void test_hidden_join_view_open_has_no_password_prompt(void) {
    // An OPEN network needs no password: step two must not show an empty password field.
    char out[4096];
    provision_hidden_join_view_render("Attic", false, out, sizeof(out));
    TEST_ASSERT_NULL(strstr(out, "<input type=password"));
    TEST_ASSERT_NOT_NULL(strstr(out, "class=join"));
}

void test_hidden_join_view_open_ships_no_show_hide_script(void) {
    // Nothing to show/hide when there is no password field — the toggle's own JS should not be
    // sent down for a view that has no button wired to it.
    char out[4096];
    provision_hidden_join_view_render("Attic", false, out, sizeof(out));
    TEST_ASSERT_NULL(strstr(out, "function tgl("));
}

void test_hidden_join_view_secured_has_password_field(void) {
    char out[4096];
    provision_hidden_join_view_render("Attic", true, out, sizeof(out));
    TEST_ASSERT_NOT_NULL(strstr(out, "<input type=password"));
}

void test_hidden_join_view_show_hide_is_an_icon_not_text(void) {
    char out[4096];
    provision_hidden_join_view_render("Attic", true, out, sizeof(out));
    const char *btn = strstr(out, "class=tgl");
    TEST_ASSERT_NOT_NULL(btn);
    const char *btn_close = strstr(btn, "</button>");
    TEST_ASSERT_NOT_NULL(btn_close);
    TEST_ASSERT_NULL(strstr(btn, ">Show<"));
    TEST_ASSERT_NULL(strstr(btn, ">Hide<"));
    const char *svg = strstr(btn, "<svg class=ic");
    TEST_ASSERT_TRUE(svg != NULL && svg < btn_close);
    TEST_ASSERT_NOT_NULL(strstr(btn, "aria-label=\"Show password\""));
}

void test_hidden_join_view_carries_ssid_and_sec_hidden(void) {
    char out[4096];
    provision_hidden_join_view_render("Attic", true, out, sizeof(out));
    TEST_ASSERT_NOT_NULL(strstr(out, "name=ssid value=\"Attic\""));
    TEST_ASSERT_NOT_NULL(strstr(out, "name=sec value=wpa"));
}

void test_hidden_join_view_open_posts_sec_open(void) {
    char out[4096];
    provision_hidden_join_view_render("Attic", false, out, sizeof(out));
    TEST_ASSERT_NOT_NULL(strstr(out, "name=sec value=open"));
    TEST_ASSERT_NOT_NULL(strstr(out, "method=post action=/join-hidden"));
}

void test_hidden_join_view_escapes_a_malicious_ssid(void) {
    char out[4096];
    provision_hidden_join_view_render("\"><script>x</script>", true, out, sizeof(out));
    TEST_ASSERT_NULL(strstr(out, "\"><script>"));
    TEST_ASSERT_NOT_NULL(strstr(out, "&quot;&gt;&lt;script&gt;"));
}

void test_hidden_join_view_has_back_link_to_hidden_form(void) {
    // Back from step two of the hidden-network sub-flow returns to its own step one
    // (provision_hidden_form_view_render, GET /join-hidden), not the root list.
    char out[4096];
    provision_hidden_join_view_render("Attic", true, out, sizeof(out));
    TEST_ASSERT_NOT_NULL(strstr(out, "<a class=back href=\"/join-hidden\" aria-label=\"Back\">"));
    TEST_ASSERT_NULL(strstr(out, "history.back"));
}

void test_hidden_join_view_never_overflows(void) {
    char out[64];
    size_t len = provision_hidden_join_view_render("SomeNetworkName", true, out, sizeof(out));
    TEST_ASSERT_LESS_OR_EQUAL(sizeof(out) - 1, len);
    TEST_ASSERT_EQUAL('\0', out[sizeof(out) - 1]);
}

// ── Join feedback: button goes busy immediately, a static hint says what happens next ────────

void test_join_view_submit_disables_button_via_busy_script(void) {
    char out[4096];
    provision_join_view_render("Home", out, sizeof(out));
    TEST_ASSERT_NOT_NULL(strstr(out, "onsubmit=\"return busy(this)\""));
    TEST_ASSERT_NOT_NULL(strstr(out, "function busy("));
}

void test_join_view_hint_appears_before_the_button_and_before_any_request(void) {
    // A message rendered before the form submits is the only one a page that dies mid-request
    // can ever deliver — it must already be in the markup, not injected after tapping Join.
    char out[4096];
    provision_join_view_render("Home", out, sizeof(out));
    const char *hint = strstr(out, "class=hint");
    const char *button = strstr(out, "class=join>Join<");
    TEST_ASSERT_NOT_NULL(hint);
    TEST_ASSERT_NOT_NULL(button);
    TEST_ASSERT_TRUE(hint < button);
    TEST_ASSERT_NOT_NULL(strstr(out, "goes quiet"));
}

void test_hidden_join_view_open_has_busy_script_but_no_toggle(void) {
    char out[4096];
    provision_hidden_join_view_render("Attic", false, out, sizeof(out));
    TEST_ASSERT_NOT_NULL(strstr(out, "onsubmit=\"return busy(this)\""));
    TEST_ASSERT_NOT_NULL(strstr(out, "function busy("));
    TEST_ASSERT_NULL(strstr(out, "function tgl("));
}

void test_hidden_join_view_secured_has_busy_script_and_toggle(void) {
    char out[4096];
    provision_hidden_join_view_render("Attic", true, out, sizeof(out));
    TEST_ASSERT_NOT_NULL(strstr(out, "function busy("));
    TEST_ASSERT_NOT_NULL(strstr(out, "function tgl("));
}

void test_hidden_join_view_hint_appears_before_the_button(void) {
    char out[4096];
    provision_hidden_join_view_render("Attic", false, out, sizeof(out));
    const char *hint = strstr(out, "class=hint");
    const char *button = strstr(out, "class=join>Join<");
    TEST_ASSERT_NOT_NULL(hint);
    TEST_ASSERT_NOT_NULL(button);
    TEST_ASSERT_TRUE(hint < button);
}

void test_join_view_never_overflows_with_busy_markup(void) {
    char out[64];
    size_t len = provision_join_view_render("SomeNetworkName", out, sizeof(out));
    TEST_ASSERT_LESS_OR_EQUAL(sizeof(out) - 1, len);
    TEST_ASSERT_EQUAL('\0', out[sizeof(out) - 1]);
}

// ── provision_result_render ───────────────────────────────────────────────────

void test_result_failure_has_a_back_link_so_retry_is_reachable(void) {
    char out[4096];
    provision_result_render(0, "Home", out, sizeof(out));
    TEST_ASSERT_NOT_NULL(strstr(out, "<a class=back href=\"/\" aria-label=\"Back\">"));
}

void test_result_ok_has_no_back_link(void) {
    // The success page dies mid-request; nothing on it ever gets tapped, so no back link.
    char out[4096];
    provision_result_render(1, "Home", out, sizeof(out));
    TEST_ASSERT_NULL(strstr(out, "class=back"));
}

void test_result_ok_names_the_network(void) {
    char out[4096];
    provision_result_render(1, "Home", out, sizeof(out));
    TEST_ASSERT_NOT_NULL(strstr(out, "Home"));
}

void test_result_failure_says_so_and_escapes(void) {
    char out[4096];
    provision_result_render(0, "<b>Home</b>", out, sizeof(out));
    TEST_ASSERT_NULL(strstr(out, "<b>"));
    TEST_ASSERT_NOT_NULL(strstr(out, "&lt;b&gt;"));
}

// ── provision_join_attempt_view_render: the last thing the phone ever sees ───────────────────
//
// The AP comes down to make the attempt before there is any way to know whether it succeeds
// (provision.c's join_attempt_task), so this page can never say joined/failed — its one job is
// to send the owner to the knob's own screen. That instruction must be the headline; the network
// name and the "going quiet on purpose" detail are the supporting line underneath it.

void test_join_attempt_view_headline_sends_to_the_knob(void) {
    char out[4096];
    provision_join_attempt_view_render("Home", out, sizeof(out));
    const char *h1 = strstr(out, "<h1");
    TEST_ASSERT_NOT_NULL(h1);
    const char *h1_close = strstr(h1, "</h1>");
    TEST_ASSERT_NOT_NULL(h1_close);
    TEST_ASSERT_NOT_NULL(strstr(h1, "knob"));
    TEST_ASSERT_TRUE(strstr(h1, "knob") < h1_close);
}

void test_join_attempt_view_names_the_network_after_the_headline(void) {
    char out[4096];
    provision_join_attempt_view_render("Home", out, sizeof(out));
    const char *h1_close = strstr(out, "</h1>");
    const char *ssid = strstr(out, "Home");
    TEST_ASSERT_NOT_NULL(h1_close);
    TEST_ASSERT_NOT_NULL(ssid);
    TEST_ASSERT_TRUE(h1_close < ssid);
}

void test_join_attempt_view_says_the_page_is_about_to_go_quiet(void) {
    char out[4096];
    provision_join_attempt_view_render("Home", out, sizeof(out));
    TEST_ASSERT_NOT_NULL(strstr(out, "quiet"));
    TEST_ASSERT_NOT_NULL(strstr(out, "expected"));
}

void test_join_attempt_view_escapes_a_malicious_ssid(void) {
    char out[4096];
    provision_join_attempt_view_render("<script>alert(1)</script>", out, sizeof(out));
    TEST_ASSERT_NULL(strstr(out, "<script>alert"));
    TEST_ASSERT_NOT_NULL(strstr(out, "&lt;script&gt;"));
}

void test_join_attempt_view_has_nothing_to_tap(void) {
    // The response is already on its way out when the AP comes down — nothing here will ever be
    // tapped. No back link, no button, no form, no script.
    char out[4096];
    provision_join_attempt_view_render("Home", out, sizeof(out));
    TEST_ASSERT_NULL(strstr(out, "class=back"));
    TEST_ASSERT_NULL(strstr(out, "<button"));
    TEST_ASSERT_NULL(strstr(out, "<form"));
    TEST_ASSERT_NULL(strstr(out, "<script"));
}

void test_join_attempt_view_uses_knob_palette(void) {
    char out[4096];
    provision_join_attempt_view_render("Home", out, sizeof(out));
    TEST_ASSERT_NOT_NULL(strstr(out, "#111315"));   // KNOB_SOD — ground
}

void test_join_attempt_view_never_overflows(void) {
    char out[64];
    size_t len = provision_join_attempt_view_render("SomeNetworkName", out, sizeof(out));
    TEST_ASSERT_LESS_OR_EQUAL(sizeof(out) - 1, len);
    TEST_ASSERT_EQUAL('\0', out[sizeof(out) - 1]);
}

// ── restyle: the knob's own palette, inline, thumb-sized targets ─────────────

void test_page_style_uses_knob_palette(void) {
    char out[4096];
    provision_page_render(NULL, 0, out, sizeof(out));
    TEST_ASSERT_NOT_NULL(strstr(out, "#111315"));   // KNOB_SOD — ground
    TEST_ASSERT_NOT_NULL(strstr(out, "#262A2D"));   // KNOB_SKAAL — cards
    TEST_ASSERT_NOT_NULL(strstr(out, "#E8AB76"));   // KNOB_SOLBRAENDT — primary action
    TEST_ASSERT_NOT_NULL(strstr(out, "#A5ACAE"));   // KNOB_TAAGE_TURN — secondary text
    TEST_ASSERT_NOT_NULL(strstr(out, "#7E8E99"));   // KNOB_DIS — hairlines
}

void test_result_failure_uses_battery_low_color(void) {
    char out[4096];
    provision_result_render(0, "Home", out, sizeof(out));
    TEST_ASSERT_NOT_NULL(strstr(out, "#F0665E"));   // KNOB_BATTERY_LOW
}

void test_page_style_sets_minimum_tap_target_height(void) {
    char out[4096];
    provision_page_render(NULL, 0, out, sizeof(out));
    TEST_ASSERT_NOT_NULL(strstr(out, "56px"));
}

void test_page_everything_is_inline_no_external_resources(void) {
    char out[4096];
    provision_page_render(NULL, 0, out, sizeof(out));
    TEST_ASSERT_NULL(strstr(out, "http://"));
    TEST_ASSERT_NULL(strstr(out, "https://"));
    TEST_ASSERT_NULL(strstr(out, "<link "));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_escape_passes_plain_text);
    RUN_TEST(test_escape_every_special_char);
    RUN_TEST(test_escape_truncates_without_overflow);
    RUN_TEST(test_page_opens_with_radio_limits_heading);
    RUN_TEST(test_page_escapes_a_malicious_ssid);
    RUN_TEST(test_page_lists_networks_strongest_first_order);
    RUN_TEST(test_page_shows_band_label);
    RUN_TEST(test_page_row_never_contains_a_password_field);
    RUN_TEST(test_page_never_renders_a_lock_emoji);
    RUN_TEST(test_page_locked_row_links_to_join_view);
    RUN_TEST(test_page_open_row_posts_directly_no_second_step);
    RUN_TEST(test_page_open_row_goes_busy_on_submit_same_as_the_step_two_views);
    RUN_TEST(test_page_open_row_escapes_ssid_in_attribute_context);
    RUN_TEST(test_page_locked_and_open_rows_use_different_icons);
    RUN_TEST(test_page_locked_row_uses_vendored_lucide_lock_icon);
    RUN_TEST(test_open_row_uses_vendored_lucide_lock_open_icon);
    RUN_TEST(test_join_view_uses_vendored_lucide_eye_icon);
    RUN_TEST(test_join_view_eye_icon_is_byte_identical_before_and_after_toggle);
    RUN_TEST(test_join_view_uses_vendored_lucide_eye_off_icon_in_toggle_script);
    RUN_TEST(test_page_ssid_url_escaped_in_href);
    RUN_TEST(test_page_ssid_with_every_special_char_survives_the_whole_two_step_path);
    RUN_TEST(test_page_render_never_overflows);
    RUN_TEST(test_page_with_no_networks_still_renders_heading);
    RUN_TEST(test_page_has_no_text_input_anywhere);
    RUN_TEST(test_page_hidden_network_row_at_the_end_links_to_its_own_view);
    RUN_TEST(test_page_hidden_network_row_is_shaped_like_other_rows);
    RUN_TEST(test_hidden_network_row_has_a_wifi_icon);
    RUN_TEST(test_hidden_network_row_wifi_icon_is_vendored_lucide);
    RUN_TEST(test_hidden_form_view_has_no_password_field);
    RUN_TEST(test_hidden_form_view_submits_via_get_to_step_two);
    RUN_TEST(test_hidden_form_view_offers_ssid_and_security_type);
    RUN_TEST(test_hidden_form_view_never_overflows);
    RUN_TEST(test_join_view_names_the_network);
    RUN_TEST(test_join_view_has_password_field_and_join_button);
    RUN_TEST(test_join_view_carries_ssid_in_hidden_field);
    RUN_TEST(test_join_view_escapes_a_malicious_ssid);
    RUN_TEST(test_join_view_password_field_disables_ios_autocapitalize);
    RUN_TEST(test_join_view_defines_the_shared_show_hide_toggle_once);
    RUN_TEST(test_join_view_show_hide_is_an_icon_not_text);
    RUN_TEST(test_join_view_show_hide_button_has_aria_label);
    RUN_TEST(test_join_view_has_back_link_to_root);
    RUN_TEST(test_join_view_back_link_uses_vendored_chevron_left_icon);
    RUN_TEST(test_back_link_has_square_56px_tap_target);
    RUN_TEST(test_join_view_never_overflows);
    RUN_TEST(test_hidden_join_view_open_has_no_password_prompt);
    RUN_TEST(test_hidden_join_view_open_ships_no_show_hide_script);
    RUN_TEST(test_hidden_join_view_secured_has_password_field);
    RUN_TEST(test_hidden_join_view_show_hide_is_an_icon_not_text);
    RUN_TEST(test_hidden_join_view_carries_ssid_and_sec_hidden);
    RUN_TEST(test_hidden_join_view_open_posts_sec_open);
    RUN_TEST(test_hidden_join_view_escapes_a_malicious_ssid);
    RUN_TEST(test_hidden_join_view_has_back_link_to_hidden_form);
    RUN_TEST(test_hidden_join_view_never_overflows);
    RUN_TEST(test_join_view_submit_disables_button_via_busy_script);
    RUN_TEST(test_join_view_hint_appears_before_the_button_and_before_any_request);
    RUN_TEST(test_hidden_join_view_open_has_busy_script_but_no_toggle);
    RUN_TEST(test_hidden_join_view_secured_has_busy_script_and_toggle);
    RUN_TEST(test_hidden_join_view_hint_appears_before_the_button);
    RUN_TEST(test_join_view_never_overflows_with_busy_markup);
    RUN_TEST(test_result_failure_has_a_back_link_so_retry_is_reachable);
    RUN_TEST(test_result_ok_has_no_back_link);
    RUN_TEST(test_result_ok_names_the_network);
    RUN_TEST(test_result_failure_says_so_and_escapes);
    RUN_TEST(test_join_attempt_view_headline_sends_to_the_knob);
    RUN_TEST(test_join_attempt_view_names_the_network_after_the_headline);
    RUN_TEST(test_join_attempt_view_says_the_page_is_about_to_go_quiet);
    RUN_TEST(test_join_attempt_view_escapes_a_malicious_ssid);
    RUN_TEST(test_join_attempt_view_has_nothing_to_tap);
    RUN_TEST(test_join_attempt_view_uses_knob_palette);
    RUN_TEST(test_join_attempt_view_never_overflows);
    RUN_TEST(test_page_style_uses_knob_palette);
    RUN_TEST(test_result_failure_uses_battery_low_color);
    RUN_TEST(test_page_style_sets_minimum_tap_target_height);
    RUN_TEST(test_page_everything_is_inline_no_external_resources);
    return UNITY_END();
}
