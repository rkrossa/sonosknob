// provision_page_pure.c — see provision_page_pure.h.
#include "provision_page_pure.h"
#include "provision_form_pure.h"   // provision_url_escape — the href/query counterpart to html_escape
#include "provision_icons.h"       // vendored Lucide lock/lock-open/eye/eye-off markup
#include "provision_scratch.h"
#include "tokens.h"   // the knob's own palette; no ESP-IDF/LVGL in this header, safe for pure C
#include <stdio.h>
#include <string.h>

// File-scope scratch, not function locals: root_get/join_post/hidden_join_post/join_get/
// hidden_join_get all run on esp_http_server's one worker task (4096 B, internal RAM — see
// provision_scratch.h), and a style[1536]+esc[198]+row[1036] stacked on that task's own frame
// plus root_get's own network-list copy is what overflowed it. Safe to share: only one httpd
// request is ever in flight (one worker task), and each buffer is fully consumed before the
// function that wrote it returns, so nothing here is live across two calls.
static PROVISION_SCRATCH_ATTR char s_style[2048];
static PROVISION_SCRATCH_ATTR char s_esc[PROVISION_SSID_CAP * 6];     // worst case every byte becomes &quot; (6 chars)
static PROVISION_SCRATCH_ATTR char s_url[PROVISION_SSID_CAP * 3];     // worst case every byte becomes %XX
static PROVISION_SCRATCH_ATTR char s_row[2 * (PROVISION_SSID_CAP * 6) + 640];  // row's fixed HTML plus two copies of s_esc
static PROVISION_SCRATCH_ATTR char s_line[(PROVISION_SSID_CAP * 6) + 96];
static PROVISION_SCRATCH_ATTR char s_script[1024];   // PAGE_SCRIPT built around ICON_EYE/ICON_EYE_OFF

size_t provision_html_escape(const char *in, char *out, size_t cap) {
    if (cap == 0) return 0;
    size_t o = 0;
    for (const char *p = in; in && *p != '\0'; p++) {
        const char *rep;
        switch (*p) {
            case '&':  rep = "&amp;";  break;
            case '<':  rep = "&lt;";   break;
            case '>':  rep = "&gt;";   break;
            case '"':  rep = "&quot;"; break;
            case '\'': rep = "&#39;";  break;
            default: {
                if (o + 1 >= cap) { out[cap - 1] = '\0'; return o; }
                out[o++] = *p;
                continue;
            }
        }
        size_t rlen = strlen(rep);
        if (o + rlen >= cap) { out[cap - 1] = '\0'; return o; }
        memcpy(out + o, rep, rlen);
        o += rlen;
    }
    out[o] = '\0';
    return o;
}

// Appends src to *pos within buf[cap), truncating (not overflowing) if it would not fit, and
// always keeping buf NUL-terminated.
static void append(char *buf, size_t cap, size_t *pos, const char *src) {
    size_t room = (*pos < cap) ? cap - *pos : 0;
    if (room == 0) return;
    size_t n = strlen(src);
    if (n >= room) n = room - 1;
    memcpy(buf + *pos, src, n);
    *pos += n;
    buf[*pos < cap ? *pos : cap - 1] = '\0';
}

// Shared by both pages so the knob's palette (components/theme/include/tokens.h) is typed in
// exactly one place — everything inline, no stylesheet link, since the phone joining the AP has
// no internet to fetch one from. 56px is the minimum tap target the owner asked for; 17px input
// text keeps iOS from zooming in on focus.
static void build_style(char *style, size_t cap) {
    snprintf(style, cap,
        "<style>"
        ":root{color-scheme:dark}"
        "*{box-sizing:border-box}"
        "body{margin:0;background:#%06X;color:#%06X;font-family:-apple-system,BlinkMacSystemFont,"
        "'Segoe UI',Roboto,sans-serif;padding:24px 16px 48px;font-size:17px}"
        "h1,h2{color:#%06X;font-weight:600;margin:0 0 20px}"
        "h2{margin:28px 0 12px;font-size:15px}"
        "ul{list-style:none;margin:0;padding:0}"
        "li{background:#%06X;border-radius:14px;margin-bottom:14px}"
        "li>a.row,li>button.row{all:unset;box-sizing:border-box;display:flex;color:inherit;"
        "cursor:pointer;width:100%%;padding:16px}"
        ".row{align-items:center;justify-content:space-between;min-height:56px;gap:12px}"
        ".ssid{color:#%06X;font-weight:500;overflow-wrap:anywhere}"
        ".meta{display:flex;align-items:center;gap:6px;color:#%06X;font-size:13px;white-space:nowrap}"
        ".ic{width:18px;height:18px;flex:none;fill:none;stroke:currentColor;stroke-width:2;"
        "stroke-linecap:round;stroke-linejoin:round}"
        "form.listed{padding:16px}"
        "h1.join-ssid{padding:0 16px}"
        "input[type=text],input[type=password]{width:100%%;height:56px;margin-top:12px;"
        "border:1px solid #%06X;border-radius:10px;background:#%06X;color:#%06X;"
        "font-size:17px;padding:0 14px}"
        ".pwrow{display:flex;gap:10px;margin-top:12px}"
        ".pwrow input{margin-top:0;flex:1;min-width:0}"
        "button{height:56px;min-height:56px;border:none;border-radius:10px;font-size:16px;"
        "font-weight:600;padding:0 20px}"
        ".join{width:100%%;margin-top:14px;background:#%06X;color:#%06X}"
        ".tgl{background:none;border:1px solid #%06X;color:#%06X;min-width:56px;"
        "display:flex;align-items:center;justify-content:center}"
        "a.back{all:unset;box-sizing:border-box;display:flex;align-items:center;"
        "justify-content:center;width:56px;height:56px;color:inherit;cursor:pointer}"
        "label.sec{display:flex;align-items:center;min-height:56px;gap:10px;color:#%06X}"
        "input[type=radio]{width:22px;height:22px}"
        ".ok{color:#%06X}"
        ".fail{color:#%06X}"
        ".hint{color:#%06X;font-size:13px;line-height:1.4;margin:14px 0 0}"
        "</style>",
        KNOB_SOD, KNOB_TAAGE_TURN,
        KNOB_TAAGE_TURN,
        KNOB_SKAAL,
        KNOB_KRIDT,
        KNOB_TAAGE_TURN,
        KNOB_DIS, KNOB_SOD, KNOB_KRIDT,
        KNOB_SOLBRAENDT, KNOB_SOD,
        KNOB_DIS, KNOB_TAAGE_TURN,
        KNOB_TAAGE_TURN,
        KNOB_SOLBRAENDT,
        KNOB_BATTERY_LOW,
        KNOB_TAAGE_TURN);
}

static const char *PAGE_HEAD_OPEN =
    "<!doctype html><html><head><meta charset=utf-8>"
    "<meta name=viewport content=\"width=device-width,initial-scale=1,maximum-scale=1\">"
    "<title>Knob Wi-Fi setup</title>";
static const char *PAGE_HEAD_CLOSE =
    "</head><body>"
    "<h1>Supported: Wi-Fi 4 (802.11 b/g/n), 2.4 GHz</h1>";
// One toggle, shared by every password field's Show/Hide button — defined once, called by
// onclick=tgl(this) wherever it is needed. The button is icon-only (ICON_EYE/ICON_EYE_OFF, from
// provision_icons.h — vendored Lucide markup, same currentColor/.ic treatment as the lock icons),
// so the toggle swaps both the icon markup and the aria-label a screen reader announces, never
// just a text node. build_script() reads ICON_EYE/ICON_EYE_OFF straight from the header into the
// JS var EYE/EYEOFF strings, so the first paint (ICON_EYE, used directly below) and every toggle
// afterwards render from the one vendored copy, never two hand-kept-in-sync ones.
static void build_script(char *script, size_t cap) {
    snprintf(script, cap,
        "<script>"
        "var EYE='%s';"
        "var EYEOFF='%s';"
        "function tgl(b){var i=b.previousElementSibling;var wasHidden=(i.type=='password');"
        "i.type=wasHidden?'text':'password';"
        "b.innerHTML=wasHidden?EYEOFF:EYE;"
        "b.setAttribute('aria-label',wasHidden?'Hide password':'Show password');}"
        "</script>",
        ICON_EYE, ICON_EYE_OFF);
}
static const char *PAGE_TAIL = "</body></html>";

// Shared by every form that POSTs to /join or /join-hidden: the join itself can take up to 15 s,
// so onsubmit=busy(this) marks the button busy the instant it is tapped — before the request
// even goes out — so a second impatient tap can't fire a second join. A static <p class=hint>
// next to the button (not this script) is what tells the owner the page is about to go quiet on
// purpose: if the join succeeds, the AP closes mid-request and nothing more can ever render, so
// the explanation has to already be on the page, not something this script injects afterwards.
static const char *BUSY_SCRIPT =
    "<script>function busy(f){var b=f.querySelector('button[type=submit]');"
    "b.disabled=true;b.textContent='Joining…';return true;}</script>";
static const char *JOIN_HINT =
    "<p class=hint>This leaves the setup network for yours. If the page goes quiet, "
    "that is success &mdash; your phone will drop back to its own Wi-Fi.</p>";

// Icon-only back link, the owner's 56px square tap target, to href — a real <a>, never
// onclick=history.back(): a captive-portal WebView's JS history is unreliable and can leave the
// sheet stuck. ICON_BACK is Lucide chevron-left (provision_icons.h); aria-label is what a screen
// reader has in place of visible text.
static void append_back_link(char *buf, size_t cap, size_t *pos, const char *href) {
    snprintf(s_line, sizeof(s_line),
             "<a class=back href=\"%s\" aria-label=\"Back\">%s</a>", href, ICON_BACK);
    append(buf, cap, pos, s_line);
}

static const char *band_label(provision_band_t band) {
    switch (band) {
        case PROVISION_BAND_2_4GHZ: return "2.4 GHz";
        case PROVISION_BAND_5GHZ:   return "5 GHz";
        default:                    return "";
    }
}

// One row per scanned network: name, band, lock/unlock icon — nothing else, the password field
// moved to its own step-two view. An open row's whole row IS the join form (one tap, no second
// screen, no password field ever shown for a network that does not want one); a secured row's
// whole row is a link to GET /join?ssid=... (provision_join_view_render), step two.
static void append_row(char *buf, size_t cap, size_t *pos, const provision_net_t *net) {
    provision_html_escape(net->ssid, s_esc, sizeof(s_esc));
    const char *band = band_label(net->band);
    if (net->secure) {
        provision_url_escape(net->ssid, s_url, sizeof(s_url));
        snprintf(s_row, sizeof(s_row),
                 "<li><a class=row href=\"/join?ssid=%s\">"
                 "<span class=ssid>%s</span><span class=meta>%s%s</span>"
                 "</a></li>",
                 s_url, s_esc, band, ICON_LOCK);
    } else {
        // The whole row IS the control (one tap posts straight to /join, no second screen) —
        // same double-tap/no-feedback gap the step-two views already closed with busy(this);
        // busy() finds this form's own button[type=submit] (the row itself) and disables it.
        snprintf(s_row, sizeof(s_row),
                 "<li><form method=post action=/join onsubmit=\"return busy(this)\">"
                 "<input type=hidden name=ssid value=\"%s\">"
                 "<button type=submit class=row>"
                 "<span class=ssid>%s</span><span class=meta>%s%s</span>"
                 "</button></form></li>",
                 s_esc, s_esc, band, ICON_OPEN);
    }
    append(buf, cap, pos, s_row);
}

size_t provision_page_render(const provision_net_t *nets, size_t n, char *out, size_t cap) {
    if (cap == 0) return 0;
    size_t pos = 0;
    build_style(s_style, sizeof(s_style));

    append(out, cap, &pos, PAGE_HEAD_OPEN);
    append(out, cap, &pos, s_style);
    append(out, cap, &pos, PAGE_HEAD_CLOSE);
    append(out, cap, &pos, "<ul>");
    for (size_t i = 0; i < n && nets; i++) {
        append_row(out, cap, &pos, &nets[i]);
    }
    // A hidden network answers no probe, so it never appears as a scanned row above — one more
    // row, the same li>a.row shape a secured network's row uses (now with its own icon, a wifi
    // glyph, so it reads as a row like the others rather than a bare line of text), linking to
    // its own view (provision_hidden_form_view_render) rather than embedding a form inline here.
    // That view is step one of its own sub-flow (ssid + type); the password, if the chosen type
    // needs one, is step two (provision_hidden_join_view_render). Keeping both off this page
    // means nothing on the list a phone's browser could choose to focus on load.
    snprintf(s_row, sizeof(s_row),
             "<li><a class=row href=\"/join-hidden\">"
             "<span class=ssid>Hidden network</span><span class=meta>%s</span>"
             "</a></li>",
             ICON_WIFI);
    append(out, cap, &pos, s_row);
    append(out, cap, &pos, "</ul>");
    append(out, cap, &pos, BUSY_SCRIPT);   // shared by every open row's onsubmit=busy(this) above
    append(out, cap, &pos, PAGE_TAIL);
    return pos;
}

// Step one of the hidden-network sub-flow, its own view reached from the list page's foot row:
// the typed ssid and its hand-picked security type (a hidden network answers no probe, so these
// cannot be read off a scan record the way a listed row's can). Submits via GET so the step
// survives even inside a captive-portal browser's restricted WebView, straight to step two
// (provision_hidden_join_view_render) once /join-hidden sees a non-empty ssid.
size_t provision_hidden_form_view_render(char *out, size_t cap) {
    if (cap == 0) return 0;
    build_style(s_style, sizeof(s_style));
    size_t pos = 0;
    append(out, cap, &pos, PAGE_HEAD_OPEN);
    append(out, cap, &pos, s_style);
    append(out, cap, &pos, "</head><body>");
    append(out, cap, &pos, "<h1 class=join-ssid>Hidden network</h1>");
    append(out, cap, &pos,
           "<form class=listed method=get action=/join-hidden>"
           "<input type=text name=ssid placeholder=\"Network name\" maxlength=32 "
           "autocapitalize=off autocorrect=off spellcheck=false>"
           "<label class=sec><input type=radio name=sec value=open checked> Open</label>"
           "<label class=sec><input type=radio name=sec value=wpa> Password</label>"
           "<button type=submit class=join>Continue</button>"
           "</form>");
    append(out, cap, &pos, PAGE_TAIL);
    return pos;
}

// Step two for a listed, secured network: name, password field, Join button POSTing to /join
// with ssid carried in a hidden field. `ssid` is untrusted (round-tripped through a URL query by
// the caller) and is HTML-escaped exactly like every row in provision_page_render.
size_t provision_join_view_render(const char *ssid, char *out, size_t cap) {
    if (cap == 0) return 0;
    provision_html_escape(ssid, s_esc, sizeof(s_esc));
    build_style(s_style, sizeof(s_style));
    size_t pos = 0;
    append(out, cap, &pos, PAGE_HEAD_OPEN);
    append(out, cap, &pos, s_style);
    append(out, cap, &pos, "</head><body>");
    append_back_link(out, cap, &pos, "/");   // this view is reached from the root list
    snprintf(s_line, sizeof(s_line), "<h1 class=join-ssid>%s</h1>", s_esc);
    append(out, cap, &pos, s_line);
    snprintf(s_row, sizeof(s_row),
             "<form class=listed method=post action=/join onsubmit=\"return busy(this)\">"
             "<input type=hidden name=ssid value=\"%s\">"
             "<div class=pwrow>"
             "<input type=password name=pass placeholder=Password "
             "autocapitalize=off autocorrect=off spellcheck=false>"
             "<button type=button class=tgl onclick=tgl(this) aria-label=\"Show password\">%s</button>"
             "</div>"
             "%s"
             "<button type=submit class=join>Join</button>"
             "</form>",
             s_esc, ICON_EYE, JOIN_HINT);
    append(out, cap, &pos, s_row);
    build_script(s_script, sizeof(s_script));
    append(out, cap, &pos, s_script);
    append(out, cap, &pos, BUSY_SCRIPT);
    append(out, cap, &pos, PAGE_TAIL);
    return pos;
}

// Step two of the hidden-network sub-flow: name, Join button, and a password field only when
// want_password is true — an open hidden network never sees an empty password prompt. POSTs to
// /join-hidden with ssid and the already-chosen sec carried in hidden fields.
size_t provision_hidden_join_view_render(const char *ssid, bool want_password, char *out, size_t cap) {
    if (cap == 0) return 0;
    provision_html_escape(ssid, s_esc, sizeof(s_esc));
    build_style(s_style, sizeof(s_style));
    size_t pos = 0;
    append(out, cap, &pos, PAGE_HEAD_OPEN);
    append(out, cap, &pos, s_style);
    append(out, cap, &pos, "</head><body>");
    append_back_link(out, cap, &pos, "/join-hidden");   // back to this sub-flow's own step one
    snprintf(s_line, sizeof(s_line), "<h1 class=join-ssid>%s</h1>", s_esc);
    append(out, cap, &pos, s_line);
    snprintf(s_row, sizeof(s_row),
             "<form class=listed method=post action=/join-hidden onsubmit=\"return busy(this)\">"
             "<input type=hidden name=ssid value=\"%s\">"
             "<input type=hidden name=sec value=%s>",
             s_esc, want_password ? "wpa" : "open");
    append(out, cap, &pos, s_row);
    if (want_password) {
        snprintf(s_row, sizeof(s_row),
               "<div class=pwrow>"
               "<input type=password name=pass placeholder=Password maxlength=64 "
               "autocapitalize=off autocorrect=off spellcheck=false>"
               "<button type=button class=tgl onclick=tgl(this) aria-label=\"Show password\">%s</button>"
               "</div>", ICON_EYE);
        append(out, cap, &pos, s_row);
    }
    append(out, cap, &pos, JOIN_HINT);
    append(out, cap, &pos, "<button type=submit class=join>Join</button></form>");
    if (want_password) {
        build_script(s_script, sizeof(s_script));
        append(out, cap, &pos, s_script);
    }
    append(out, cap, &pos, BUSY_SCRIPT);
    append(out, cap, &pos, PAGE_TAIL);
    return pos;
}

size_t provision_result_render(int ok, const char *ssid, char *out, size_t cap) {
    if (cap == 0) return 0;
    provision_html_escape(ssid, s_esc, sizeof(s_esc));
    build_style(s_style, sizeof(s_style));
    size_t pos = 0;
    append(out, cap, &pos, PAGE_HEAD_OPEN);
    append(out, cap, &pos, s_style);
    append(out, cap, &pos, "</head><body>");
    if (ok) {
        snprintf(s_line, sizeof(s_line), "<p class=ok>Joining %s&hellip;</p>", s_esc);
        append(out, cap, &pos, s_line);
    } else {
        // Recoverable, not a dead end: a wrong password is the common case, so a back link
        // returns to the network list rather than leaving the phone stuck on a failure page.
        append_back_link(out, cap, &pos, "/");
        snprintf(s_line, sizeof(s_line),
                 "<p class=fail>Could not join %s. Check the password and try again.</p>", s_esc);
        append(out, cap, &pos, s_line);
    }
    append(out, cap, &pos, PAGE_TAIL);
    return pos;
}

size_t provision_join_attempt_view_render(const char *ssid, char *out, size_t cap) {
    if (cap == 0) return 0;
    provision_html_escape(ssid, s_esc, sizeof(s_esc));
    build_style(s_style, sizeof(s_style));
    size_t pos = 0;
    append(out, cap, &pos, PAGE_HEAD_OPEN);
    append(out, cap, &pos, s_style);
    append(out, cap, &pos, "</head><body>");
    append(out, cap, &pos, "<h1 class=join-ssid>Check the knob</h1>");
    snprintf(s_row, sizeof(s_row),
             "<p class=hint>Connecting to %s. This page is about to go quiet &mdash; "
             "that is expected.</p>",
             s_esc);
    append(out, cap, &pos, s_row);
    append(out, cap, &pos, PAGE_TAIL);
    return pos;
}
