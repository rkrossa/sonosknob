# sonosknob

A kitchen-table remote for Sonos on a 1.8" round knob display (Guition JC3636K518C / Waveshare
ESP32-S3-Knob-Touch-LCD-1.8). Turn the knob to pick a speaker, turn it to set the volume, tap to
play a favorite. Nothing else: no setup screens, no account management, no service browsing.

The device controls the Sonos system you already own. It uses the accounts, favorites and
playlists configured in the Sonos app and never signs in to anything itself.

## What it does

- Pick a speaker from the ones found on the network.
- Set that speaker's volume, and mute it.
- Play a Sonos favorite or a Sonos playlist on it.
- Group speakers so they play the same thing, and ungroup them again.
- Leave a speaker on its own programme while another plays something else.

## How it talks to Sonos

Directly, over the local network, with the UPnP control protocol every Sonos player answers on
port 1400. Players are found with an SSDP M-SEARCH; actions are SOAP posts to `AVTransport`,
`RenderingControl` and `ContentDirectory`. No cloud service, no OAuth, no internet access, and
nothing to renew.

Verified against Sonos system software **27.4.1** on a three-room household (a bonded stereo
pair, a single speaker, and a Beam with a subwoofer): discovery, topology, transport and volume
all answer. That is the post-rewrite generation, the one local control was widely expected to
stop working on.

That choice is also the hedge against Sonos changing its platform APIs: the cloud Control API has
been reshaped more than once, while local UPnP control is what the Sonos app itself has always
spoken. To keep the option open anyway, everything above the wire is written against one narrow
interface:

```
app / UI  →  sonos_ctl (actions: list players, set volume, play item, group)
                 ↓
            transport  →  local UPnP today; a second backend can be added without touching the UI
```

The pure layers — discovery parsing, SOAP encoding, DIDL parsing, selection and grouping state —
have no ESP-IDF dependency and are tested on the host with gcc + Unity.

## Layout

```
components/sonos/    sonos_ssdp   discovery request + response parsing (pure)
                     sonos_soap   UPnP action encoding (pure)
                     sonos_didl   XML and DIDL-Lite decoding (pure); reads each field from the
                                  escaped text directly, never by un-escaping a whole document
                                  into one fixed buffer
                     sonos_model  selection, volume, list cursor, grouping (pure)
components/net/      Wi-Fi join, HTTP client, on-device HTTP server
components/ui/       panel, touch, knob (polled decode, not interrupt-driven), backlight, LVGL
                     port
components/app/      screens and the state machine
components/board/    every pin and capability flag for the JC3636K518C
test/host/           Unity suites for the pure modules; the fake LVGL starts labels as "Text",
                     matching the real library
scripts/             build.sh, flash.sh, test.sh, testctl.py, gen-fonts.sh
```

`docs/superpowers/specs/` holds design documents for landed features — design-process history,
not current specification.

## Build, flash, test

No Wi-Fi credentials are compiled in. A fresh knob has none stored, opens its own AP
(`Knob-setup`) and shows a QR for it; join with a phone, pick the IoT network the speakers are on
from the page it serves, and the knob joins and remembers it in NVS from then on — the ESP32-S3
radio is 2.4 GHz only, and the knob must sit on the same subnet as the players for discovery to
reach them.

```bash
scripts/build.sh          # idf.py build inside espressif/idf:release-v5.3
scripts/flash.sh          # full flash, first time
scripts/flash.sh /dev/ttyACM0 app   # app only, afterwards: port first, then the mode
scripts/test.sh           # host unit tests + pin/click-event/safe-circle/selection/stack lints
scripts/testctl.py snap shot.png   # screenshot straight off the device
```

What each of those needs, since a missing one is the usual reason something will not build:

- `build.sh` uses `idf.py` if it is on PATH and otherwise runs the build inside Docker, image
  `espressif/idf:release-v5.3` (override with `IDF_IMAGE`). So either an ESP-IDF 5.3 install or
  Docker, not both. The first build downloads the managed components named in
  `main/idf_component.yml` at the versions pinned in `dependencies.lock`, so it needs the network
  once; after that `managed_components/` is a local cache and is deliberately not committed.
- `flash.sh` fetches its own pinned `esptool` binary (Espressif's standalone release, not a pip
  install) into `.cache/esptool/` on first run and reuses it after that. The host needs `curl` or
  `wget` and nothing else — no Python, no `esptool` on PATH (one there is ignored).
- `testctl.py` needs `pyserial`. The `snap` verb additionally needs `ffmpeg`, which turns the raw
  RGB565 framebuffer into a PNG.
- `test.sh` needs only `gcc` (override with `CC`). The pure modules have no ESP-IDF dependency,
  which is the point of keeping them pure.
- `gen-fonts.sh` needs a `python3` with `fontTools`, and `lv_font_conv` through `npx`, so Node as
  well. It is only needed when a font range or an icon changes; the generated fonts are committed.
- On WSL the board is not visible until it is attached from Windows with
  `usbipd attach --wsl --busid <id>`. The knob enumerates as `303a:1001`; a `1a86:7523` CH340
  means the cable is in the vendor UART socket and neither flashing nor `testctl.py` will work.

### From a clone, with nothing installed

Docker is the shortest path and the one that needs no ESP-IDF on the machine at all:

```bash
git clone <this repo> && cd sonosknob
python3 -m pip install pyserial           # host side: the test console (flash.sh fetches its own esptool)
scripts/test.sh                            # proves the toolchain-free half, needs only a C compiler
scripts/build.sh                           # pulls espressif/idf:release-v5.3 on first run
scripts/flash.sh <port>                    # full flash the first time: the partition table must land
```

`espressif/idf:release-v5.3` is published for both `linux/amd64` and `linux/arm64`, so an Apple
Silicon Mac pulls the native image — no `--platform`, no emulation. The first `scripts/build.sh`
downloads the image and then the managed components, so it is the one slow run.

The port differs by host and is the first argument to `flash.sh`: `/dev/cu.usbmodem…` on macOS,
`/dev/ttyACM0` on Linux and WSL. On macOS use the `cu.` device, not `tty.`, and list them with
`ls /dev/cu.*`. Both chips can appear there: `cu.usbmodem…` is the S3 and flashes,
`cu.usbserial…` is the other MCU and cannot. If neither appears, the cable is charge-only or the
plug is in the wrong orientation. `scripts/testctl.py`
has no port argument — it reads `KNOB_PORT`, defaulting to `/dev/ttyACM0`.

The firmware logs to that same port, so `cat /dev/cu.usbmodem…` (or `cat /dev/ttyACM0`) in a
spare terminal is a live view of what the knob is doing — discovery, every browse, every SOAP
call that failed with the player's own fault code, and the command queue when it drops
something. It costs nothing and it is the fastest way to tell a network problem from a firmware
one. Close it before running `testctl.py`: two readers on one serial port interleave and both
get half the bytes.

Everything else is optional and only needed for the job it does: `ffmpeg` for `testctl.py snap`,
and Node plus `python3 -m pip install fonttools` for `gen-fonts.sh`.

## Network requirements

- The knob and the speakers must be on the same subnet. Discovery is multicast; a guest VLAN or
  AP isolation blocks it.
- No internet access is required.

## What can and cannot be played

Tested against the household on Sonos 27.4.1, not assumed. A player's ContentDirectory root
offers `A:` (library), `S:` (shares), `SQ:` (saved playlists), `R:` (radio favorites), `FV:`
(favorites) and `Q:` (queues). A linked streaming service never appears there as a browsable
container.

`MusicServices#ListAvailableServices` names the household's services and how each authenticates.
Spotify and Apple Music are `AppLink`; Sonos Radio is `DeviceLink`. Asking for a session for any
of them returns UPnP 806 — the handshake belongs to the Sonos app and Sonos's
cloud, and a player will not perform it for another controller. A favorite that points into such
a service carries a cloud-scoped token, and browsing into it returns `701 NoSuchObject`.

So the music this firmware can reach is Favorites and Saved Playlists, curated in the Sonos app.
Of the household's services only DR Lyd authenticates anonymously, and reaching it would mean the
knob calling out to the internet itself, which this design deliberately does not do.

A saved playlist's own tracks were checked the same way: Browse of `Q:0` (a room's queue, after a
saved queue is loaded into it) on this household returns ordinary library tracks — `upnp:class
object.item`, `res protocolInfo="x-file-cifs:*:application/octet-stream:*"` pointing at a local
NAS share, not a streaming-service uri. A saved playlist of library tracks is
not blocked the way a streaming favorite is, so this is not a 701-shaped "this firmware cannot
reach it".

Whether a track plays to the end is settled, and settled closed: the NAS was offline for every
test, and hearing it play is no longer part of the plan. The player takes the queue, reports no
error, stops within a second and resets to track 1 — which is what a speaker does when it cannot
fetch the file. The sequence the knob sends was measured step by step and each step was confirmed
on the wire: AddURIToQueue returns the tracks it added, the transport accepts
`x-rincon-queue:<uuid>#0`, and Seek moves the position to the enqueued track, read back from
GetPositionInfo. Seek is ignored if it is sent within a few tens of milliseconds of the transport
uri, which is why it is retried until the position holds. The sequence was exercised and confirmed
on the wire; whether the file itself plays through a speaker was never going to be checked.

## Known follow-ups

- Open, reported 2026-12-03 on the owner's board: the remembered room is lost across a power
  cycle, and item 8 says it should not be. The rule is that the selection lives in RAM and is
  written to NVS only after 30 s unchanged, so a knob powered off sooner than that was never
  going to remember — but this was watched working before, so the first thing to establish is
  whether a write happens at all. `sonos_room_persist.c` holds the whole rule and
  `power_idle_sleep`'s transition into dark writes through the same compare.
- The unit is the battery variant and runs unplugged. Dimming and sleeping it landed with item
  5 and is watched working. Both battery thresholds are now measured: the cable-versus-battery
  crossing on 2026-11-25, and the level — item 11 — off a 176-minute discharge run on
  2026-12-03. Separately, the vendor firmware on the second MCU keeps its Bluetooth radio
  transmitting the whole time.
- A stream's announcement arrives as one string, and is now split: on the first `" - "`, and
  only then is anything before a `"/"` dropped as the album, which is how DR P3's
  `/ Daft Punk, Pharrell Williams - Get Lucky` becomes an artist and a title. A hyphen inside
  a title keeps the title whole, and with no separator to confirm the shape the whole string
  stays the title — an invented artist is worse than an empty line. Now seen together on the
  display, on a real station: a normal "Artist - Title" announcement parses as meant — title
  "Night Drive", artist "Faded Harbor". DR itself writes the fields the other way round, description
  first and the programme name last, so the before-the-dash-is-artist rule puts a sentence
  where an artist belongs — an observation, not a fix yet decided. Also worth recording: for a
  live stream `dc:title` is the raw stream path (`A05H.mp3?dw=600&portalid=DRSonos`), and the
  station's own name only appears on the line once the stream is stopped.
- Fixed: a starting stream no longer scrolls `_BUFFERING` across the title line. The sentinel
  filter (`sonos_is_transport_placeholder`) used to match only `..UPPERCASE..` between two dots
  each side, so a leading underscore walked straight past it. It now recognises a run of one or
  more `.`/`_` bordering uppercase-and-underscore text on at least one side — both sides, one
  side, dots, underscores, any mix — while a bare word with no border at all (a real track
  genuinely titled "BUFFERING") is left alone. Proven in the host suite only: the household is
  kept silent, so nothing has streamed to confirm it on the display.
- Fixed: a favorite the knob cannot reach is dropped from the list rather than shown refusing —
  a deliberate design choice. The "Skyline" favorite's DIDL entry had overflowed the 768-byte
  `meta`, leaving it with no `r:resMD` and genuinely nothing to send; `sonos_didl_drop_unplayable`
  (`sonos_didl.c`) now compacts a browse's parsed items in the ingest path
  (`sonos_ctl_browse.c`), before any of them reach the model, dropping exactly that shape of
  favorite (a playlist is never dropped this way — it plays off its own uri regardless of meta).
  Proven against a synthetic oversized-`r:resMD` fixture in the host suite; watched live against
  the real household, "Skyline" itself currently fits inside 768 bytes and lists as an
  ordinary playable row, so the drop has not been seen firing for this particular favorite on
  real data.
- A queue row is named by its filename — "01 Skyline.m4a", "03 Keep Your Distance.m4a".
  That is the `dc:title` the player sends, because the files are untagged, so there is nothing
  better to read. Worth knowing before it is mistaken for the title bug that was fixed.
- Reported but unverified: the volume door's group row not moving the volume. The row itself only
  shows for a real group now (a standalone room no longer gets a "Whole group" row above it),
  but whether the all-members move itself works is still unmeasured — the household has been
  silent for every test so far, so it needs watching with a real group and a volume that can be
  heard.
- The room dropdown reads heavy and plain next to the rest of the UI: the rows are flat blocks
  where the Figma screens use quieter cards, and the weight sits wrong against Now playing's
  restraint. It was styled from the Group rooms frame rather than drawn, so it needs a pass
  against the real design language — row fill, radius, text weight and the spacing between the
  sheet and the dimmed screen behind it.

## Status

Early. See the git log for what has landed.

## Next pieces of work

In order. Everything above in "Known follow-ups" that is not listed here is a fine tune and comes
after.

1. **Reach the music.** Landed. The Musik door lists the household's favorites and saved
   playlists; a tap on a row offers *play now* or *add to queue*, the dial picks and a tap
   commits, and a live stream is offered only *play now* because it has no track list to add.
   The swipe left off Now playing — the side the design meant for a streaming service's own
   library, which a player will not let another controller browse — opens the room's queue
   instead, windowed because this household's 72 tracks overrun the response buffer. Three rows
   show at once; the last is clipped by the round panel's 340 px safe-circle edge, chosen
   deliberately over narrowing the cards or taking the row pitch under the 70 px hit-area floor.
   A tap on a queue row plays that row by seeking the queue to its real position; a hold grabs the row and
   the dial moves it, committing with `ReorderTracksInQueue`, because dragging a row under a
   fingertip on a round panel is not something anyone can aim.

   One thing in it was deliberately never going to be heard: the household's NAS was offline for
   every test, and that stays closed rather than open. The reorder was proven against the real
   queue and put back, and every play was judged on what the wire said. See the note above.
2. **Volume per room.** Landed. The right door lists the rooms that play together, each with its
   own value and bar, and a row above for the group as a whole, drawn only once the room
   actually plays with others — a standalone room no longer gets a "Whole group" row that could
   do nothing its own row below it does not. Watched against a real group: the whole-group row
   at 12 with its two members on 11 and 12, turned down three, moved them to 9, 8 and 9 — every
   member by the same step, so the difference between them survives, which is what a group
   volume means. Turned back up three, all three values returned exactly.
3. **Stereo pairs.** Landed. `sonos_topology.c` records the pairing on the room that survives and
   the picker reads it: Kitchen says "Stereo pair", Bathroom "Speaker". A bonded pair carries
   `ChannelMapSet` on its visible member; the Beam carries `HTSatChanMapSet` for its sub and
   stays a speaker, which is the distinction the household was measured for — `rawtopo` dumps
   `GetZoneGroupState` verbatim the way `rawpos` dumps `GetPositionInfo`. Both shapes are in the
   host fixture, including the Beam's satellite as a nested `<Satellite>` child rather than a
   sibling member.
4. **Wi-fi without a computer.** Landed, in more loops than three, the last few of them spent on a
   real phone finding what a host-tested page could not. With nothing usable — nothing in NVS, or
   three joins failing in a row — the knob opens a WPA2 AP called `Knob-setup`, with a passphrase
   generated once from the hardware RNG and NVS-persisted (never derived from the MAC — that's the
   BSSID, broadcast in every beacon, so not a secret), shown on the screen and carried in the same
   QR string so a phone joins in one scan and opens `10.10.99.1` — 10.x rather than the esp_netif
   default 192.168.4.x, which a phone already routing to a 192.168.x home network can get confused
   by. Knob-setup is a captive portal, not just an open AP: the knob answers DNS on that address
   for every name with its own address, and the probe URLs iOS, Android and Windows each fetch on
   joining get redirected to it instead of their expected success — so the setup page opens on its
   own, the way a hotel portal does, with nothing typed.

   The page heads with the radio's own limits, `Supported: Wi-Fi 4 (802.11 b/g/n), 2.4 GHz`, then
   the scan strongest first, one row per (SSID, band) pair with a lock icon — a household that
   gives both radios the same name gets two rows, since the knob can only ever join one. Tapping a
   secured row opens its own password view; an open network joins on the tap itself, no second
   screen; a hidden network answers no probe, so it is never a scanned row — it is its own row at
   the foot, leading to its own SSID-and-security flow, since there is nothing to read off a scan
   record for it. The icons are vendored Lucide, not hand-drawn.

   The join itself takes the AP down before it is even attempted: the ESP32 has one radio for both
   the AP and the station, and with the AP still up the station can never be moved to the target
   network's channel — this was the bug that made every join to a real household network time out
   at the full fifteen seconds regardless of whether the password was right, and looked exactly
   like a typo. The AP comes down the moment the join reply is sent, the attempt runs STA-only, and
   on failure the AP comes back so there is something to scan for another try. Because the AP is
   gone for the attempt, the phone's own page can never carry the outcome — it goes quiet by
   design, and says so — so only the knob's own screen can: joining, with the network's name;
   joined; or why not, in words rather than a bare reason code.

   The setup AP exists only while the QR screen is current. "No speakers" offers the same QR after
   five seconds too (app_demo_gate.h's own accumulator, not a second clock) — a knob already on a
   network but the wrong one can be moved without a computer, not only a knob with nothing stored
   at all. A tap on that screen instead offers Demo once it has held longer still, the same gate
   Now Playing's empty-state button uses. No compiled-in credentials exist any more — NVS is the
   only source, so provisioning is the only way onto a network.

   Still open: whether the actual join outcome — wrong password against the station never finding
   the network at all — tells the right story once it lands on a real attempt, now that the AP
   comes down first. The listed-network flow has been exercised against a real phone through
   several rounds of real bugs; the hidden-network flow has not been tried on air at all.
5. **Idle dimming and sleep.** Landed, and watched end to end on the board: dim at 15 s, pitch
   black and light sleep 15 s later, and a touch bringing it back to full with live content.
   Dim is brightness only — the knob stays live and a detent both sets the volume and restores
   full. Only a wake from dark swallows its input, once. Both knob pins and the touch interrupt
   wake on a low level, which is what their resting high made correct. Waking also re-runs the
   bring-up rather than only the duty cycle: `CONFIG_PM_POWER_DOWN_CPU_IN_LIGHT_SLEEP` takes the
   peripheral bus down, so the LEDC timer and the ST77916 both come back unprogrammed, and
   `lvgl_port_resume()` restarts the tick without invalidating anything. `ESP_LOG` over USB
   Serial/JTAG turned out harmless — one stall of up to 50 ms, then silent drops.
   The cable-versus-battery millivolt threshold is measured (2026-11-25): `power_cable_on()`
   answers from the rail rather than assuming "on cable"; `power cable off` still forces the
   battery path on the bench.
6. **Touch feedback.** Landed. The sheet's twelve controls are one rule on two shapes —
   `app_touch_feedback_apply.c` puts a brass ring and a warm fill on anything held, round
   control or row alike, and the play/pause disc's existing inversion is called from there
   rather than copied. The behavioural half was already true and is now checked: every commit
   fires on release, and the overlay's press handlers are drag bookkeeping, not a commit path.
   Eleven of the twelve are wired; the music-service row has no widget, because browsing a
   streaming service is deliberately not implemented. Two things left behind: the disc inverts
   to `KNOB_MESSING` where the sheet samples `KNOB_SOLBRAENDT` like every other control, and
   `presstest` is a test-only verb that forces `LV_STATE_PRESSED`, since `tap` calls the app's
   intent functions and never touches LVGL's input device.
7. **Clean out `components/net`.** Landed. `net_serve.c`, `serve_gate.c` and `upload_plan.c` were
   the template's upload exercise; loop 1 of item 4 deleted the first two, and this round deletes
   the third. Nothing in the firmware ever called any of them. `net_http.c` stays — `sonos_ctl_http.c`
   calls `net_http_get()` for every SOAP round trip, so it is the path the whole Sonos stack runs
   on. `mbedtls` stays with it: `net_http.c` attaches `esp_crt_bundle` to both clients, which is
   what makes an https url validate rather than fail open. `esp_http_server` stays: item 4 wired
   it up to serve the provisioning page. `net_http_put*` was the only genuinely unused half of
   that file — nothing called `net_http_put_stream()` or registered a result callback — and is
   now dropped along with `NET_CHUNK`; the cert bundle stays regardless, since `net_http_get()`
   attaches it too.
8. **Remember the room across a repower.** Landed. The uuid is stored, not the index, and the
    room is re-selected when that uuid reappears after discovery; gone from the household, it
    falls back to the first. `sonos_room_persist.c` holds the whole budget rule — the selection
    lives in RAM and changes freely while the knob is turned, and NVS is written only after it
    has been unchanged for 30 s and only when it differs from what is stored. Watched on the
    board: boot picks Bathroom, the first room by name, and after a hard reset it came back
    on Kitchen. Item 5's transition into sleep will write it too, through that same compare, so
    one selection can never be written twice.
9. **Album art.** Every favorite and every playing track carries an `albumArtURI`, and the player
   serves it on port 1400 — the same image the Sonos app shows. Bundling service logos instead
   goes stale the day a service is added and ships someone else's trademark; the art from the
   household is live and needs no maintenance. Falls back to the music-note icon when there is
   no art or the fetch fails.

   Landed for the Musik rows, and seen on the display: DR P3's and DR P1's own station
   logos draw in the rows, not the fallback. `sonos_art.c` turns the wire's host-relative
   `/getaa?u=…` into a url against the owning player's `http://<ip>:1400`; a worker task does
   the blocking GET into PSRAM, because `net_http_get()` can take 8 s and nothing may block the
   LVGL thread; TJpgDec downsamples each MCU straight into a 34x34 thumbnail as it streams, so
   a full-size frame never exists; and the cache (`app_art_cache.h`, LRU, sized to the whole
   combined favorites-and-playlists list — `APP_ART_CACHE_CAP` 48, `2 * SONOS_MAX_ITEMS` —
   rather than the eight slots sized for the two rows on screen) is what makes a row scrolled
   away harmless — it stops asking, and no slot-keyed state is left to go stale. A failed fetch
   no longer takes a slot, so one timeout no longer blanks a row until reboot.

   Entering a screen that shows art sweeps that screen's whole list, not only the rows on
   screen: `app_list_scroll_fetch_order()` orders every row, the visible window first and the
   rest as backlog, and `app_musik_art_sweep()` walks that order one fetch at a time (still one
   fetch in flight ever — `app_art_decide_next_fetch`), a completed fetch's dirty flag
   re-triggering the next. The same sweep also runs the moment discovery or a wake finds the
   household again, even with no art screen open, so the list is warm by the time it is opened.
   Favorites and playlists are now browsed the moment the speakers land, not only when the
   Musik door first opens, so the discovery-time sweep finds a list to walk instead of an empty
   one — watched on the board from a cold boot, Musik never opened: both lists landed and the
   sweep found them in 6.3 s, with the surface still Home. The sweep always yields to whichever
   rows are actually on screen, never racing them, and is never a boot-time or background
   prefetch of anything beyond the one list a screen or a fresh discovery already named. Opening
   Musik no longer blanks to LOADING over rows the cold-boot browse already holds — the loaded
   flags are refreshed in place rather than reset. About 7 KB of flash for the decoder and this
   code.

   PNG art draws too, and the format is no longer decided by a branch beside the JPEG one.
   `app_art_decode.c` names the format from the body's own magic bytes (`app_art_format.c`) and
   calls one decoder per format — `app_art_jpeg.c`, `app_art_png.c` — so WebP, the one expected
   next, is a third file and two table rows, not a restructure. Content-Type is not consulted:
   the player, the radio CDN and any redirect between them can each be wrong about it.

   The PNG path cannot stream the way TJpgDec does — one zlib stream covers the whole image —
   so the size question is answered from IHDR before anything is allocated: over
   `APP_ART_DECODE_BUDGET_BYTES` (2 MiB of inflated scanlines, about a third of free PSRAM, one
   fetch in flight ever) the image is refused and the row keeps its fallback glyph. That admits
   any RGBA8 source up to 723x723 and refuses a 1500x1500 cover. There is no full-size RGB
   frame: `app_art_png_pure.c` unfilters the scanlines in place and writes the 34x34 thumbnail
   straight out of them, laying transparent pixels over the art box's own KNOB_SKAAL. The
   inflate is the ESP32-S3 ROM's miniz, so the whole format costs 3.4 KB of flash and nothing
   in internal RAM. Seen on the display: a favorite whose art is a station logo served as PNG —
   a 145x145 RGBA image that TJpgDec had been failing silently on, now draws its own logo.

   Queue rows now ask for art through the same cache, worker and sweep, windowed by the queue's
   own three-row window — wired but unproven on real data: this household's queue is local
   library files carrying no `upnp:albumArtURI` at all, the same reason those rows carry no
   artist either.

   The 320-byte uri field this added is what crash-looped the device for an evening: it took
   `sonos_model_refresh()`'s stack-local merge array to 6864 bytes inside the LVGL task's 7168,
   where a frame that big steps over the end-of-stack watchpoint instead of tripping it.
   `scripts/check-stack-structs.sh` now fails on any such buffer.

   Now playing does not get art, by decision: it has no box for it, only the 338 px volume arc,
   and the screen's restraint is the point. The rows are where art earns its place, telling one
   favorite from another at a glance.
10. **Cut to the bone and publish.** When it works: strip the household from the repo, then a
    fresh `git init` with one first commit that builds and runs. Last whatever its number:
    everything else lands first.

    The inventory was taken, so the strip was mechanical rather than a hunt. What was in the tree
    and what it became:
    - **Room names.** Danish names in the README's prose and in several host fixtures were
      renamed. Where a fixture only needed *a* name, it was renamed outright; where it was
      evidence — the topology capture with its bonded pair and its Beam satellite, the
      room-persist race, the captured `rawpos` — the shape was kept exactly and only the words
      changed. `docs/mockups/`, which carried invented rooms and favorites of its own, was
      removed entirely.
    - **One real uuid**, in the SSDP suite and a type comment, was replaced with a synthetic
      `RINCON_0123456789AB`, matching every other `RINCON_` in the tree, which was already a
      synthetic label; the fixture's value was the USN-parsing shape, not the digits.
    - **The household-subnet fixtures** were moved to TEST-NET-3 (`203.0.113.x`) with the byte
      lengths kept, since that is what the parsing edges turn on. The knob's own `10.10.99.1` is
      a design decision, not a secret, and stayed.
    - **The NAS name** and the real file path under it, used as the realistic CIFS shape in
      several fixtures, were replaced — one of them deliberately at the art-uri length boundary,
      so the replacement matched its length rather than merely its meaning.
    - **Real listening**: a captured track and artist appearing nine times as the primary DIDL
      fixture, and a second in the NAS path, were replaced with invented pairs of the same byte
      length. The DR stations are public radio and stayed.
    - **The design PNGs** were checked by eye rather than by grep: nothing rendering real room
      names or favorites as pixels remained.
    No MAC, passphrase, serial, street or family name was left anywhere in the tree.
11. **A battery icon that does not lie.** Landed and measured, not a design question any more.
    One continuous discharge run on 2026-12-03, display lit the whole way: 11569 samples at
    1 Hz into a dedicated 512 KB `drain` partition, 176 minutes falling monotonically from
    2027 mV to death at about 1340 — t=0 2027 mV, t=59 min 1907 mV, t=117 min 1792 mV, t=147 min
    1715 mV, t=171 min 1573 mV, t=176 min 1389 mV. The load was constant, so elapsed time is
    charge spent, which puts the thirds of capacity at 1907 and 1792 mV. Noise inside any
    ten-minute window was 34-60 mV peak-to-peak for the whole run, reaching 271 mV only in the
    final window as the cell collapsed. `power_battery.h` carries those two thresholds with a
    25 mV hysteresis band, in the same shape `power_cable_on()` uses — the caller carries the
    previous answer. The thresholds hold under a lit display only, which is the only state in
    which the icon can be read. The icon draws three segments plus a bolt, and already sits on
    Now Playing.

    The drain rig that produced the curve is a dedicated 512 KB append-only partition, 8-byte
    records written once a second, armed through `power drain arm`: arming erases the region,
    sets a flag in NVS that survives the cell dying, and holds the knob at full brightness so it
    never sleeps while armed on battery — it replaced a 64-entry NVS blob that filled and
    stopped writing partway through the very run it existed for.

    The rig is not removed, it is gated: `CONFIG_KNOB_POWER_DRAIN_RIG` (off by default,
    `components/power/Kconfig`) builds `power_drain.c`/`power_drain_log.c`, the idle-sleep
    inhibit that holds the display lit while armed, the `board_power` ring buffer behind
    `power log`, and the testctl verbs that drive them (`power drain`, `power drain arm`,
    `power drain clear`, `power log`) into the image. With it off — the shipped default — none of
    that is linked and those four verbs answer the unknown-command way; `power idle` and
    `power cable auto|on|off` are a separate day-to-day bench tool (README item 5) and stay
    either way. The `drain` partition itself stays in `partitions.csv` regardless: a partition row
    costs flash layout, not image bytes, so a measurement build is still a plain
    `scripts/flash.sh app`, not a full reflash with a different table. Measured
    `idf.py size` (2026-12-03): rig off 1,825,878 B total image, rig on 1,828,962 B — 3,084 B for
    the whole rig. When the cell needs measuring again in a year, build with the option on, run
    the campaign, then ship with it off again.

**A room that follows another** shows its coordinator's transport and position, and its group can
be worked from either end. The topology parser itself is exonerated with evidence, not argument: fed the
household's own captured `GetZoneGroupState` it returns the right coordinator for every member,
the bonded pair collapsed and the soundbar's sub left as a nested `<Satellite>`. The real defect
was one rule written three times — the Group rooms door and the volume door each decided group
membership in their own words, and `app_nav.c`'s copy read "does this room follow me", true only
when the anchor leads its own group. Opened from a follower, the other members came back
unticked and Apply emitted nothing, so a group could only be broken from the room leading it.
Fixed by publishing `sonos_same_group()` and having all three callers ask it, with
`check-group-rule.sh` failing any hand-rolled coordinator comparison under `components/app`.
Watched on real grouped speakers, from the follower's side throughout: the kitchen and the
bathroom were grouped from the knob itself, the follower then reported the kitchen as its
coordinator and showed the kitchen's transport, Group rooms opened from the follower with both
rooms ticked and said "Apply - 2 rooms", the volume door listed the group and both members, and
unticking the coordinator from the follower broke the group — `GetZoneGroupState` afterwards
showed the bathroom standing alone in its own group and the kitchen keeping its pair.
