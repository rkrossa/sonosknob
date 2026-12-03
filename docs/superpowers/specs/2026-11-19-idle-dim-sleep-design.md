# Idle dimming and sleep

The unit is the battery variant and runs unplugged. The panel is the largest consumer and is
lit at 80 % whenever the firmware is running, whatever the knob has been doing. This spec
covers turning it down and, on battery, turning the device off between uses.

## Behaviour

Three levels, decided by time since the last input and by whether the cable is in:

| | dim | dark | light sleep |
|---|---|---|---|
| battery | after 15 s | 15 s later | yes, at dark |
| cable | after 60 s | 60 s later | no |

Dim is 15 % backlight, against the 80 % of `BL_DEFAULT`. Dark is 0 %.

A dark panel is wanted on the cable too — a lit kitchen display at three in the morning is the
thing people actually complain about — so the cable's timings are the battery's at four times
the patience, and the only difference left between the two is the sleep. On the cable the MCU
stays awake: power is free there, and an instant wake with the model still live is worth more
than the microamps.

Dim changes the brightness and nothing else. The knob stays live and behaves exactly as it does
lit: a detent sets the volume, a tap plays, and the panel comes back to full at the same time.

From dark the two inputs part company, because they cost different things. A detent is
reversible, visible and quiet, so it applies: the volume moves and the panel lights. A tap
commits — it plays something, or picks a room — and a hand finding a black panel at two in the
morning should not wake the house. So the first tap after dark only lights the display, and the
second one, now aimed at something the person can see, does what it says. This is a rule about
the input, not about the power source: it holds on the cable, where dark is merely a dark
panel, and on battery, where dark is a sleeping MCU.

A wake from actual sleep swallows whichever input woke it, detent included, so a knob jostled
in a pocket cannot set the volume to 100.

A change of power source counts as activity: plugging in wakes the device.

## Deciding — `components/power`

`power_idle.c` is pure, no ESP-IDF, host-tested in `test/host/`. It takes time since the last
input, whether the cable is in, and the current level; it returns the level that should hold
now. The thresholds above live here and nowhere else.

The cable reading is a second pure decision: millivolts in, cable or battery out, with
hysteresis so a value sitting on the threshold cannot oscillate between the 15 s and the 5 min
rule. Both levels have to be measured before this function can be written — see Open below.

## Sleeping — the ESP-IDF side

Manual `esp_light_sleep_start()` around an explicit dark state, not `esp_pm_configure`'s
automatic light sleep. Two periodic timers run continuously today — LVGL's 5 ms tick
(`esp_lvgl_port.c`, `timer_period_ms = 5`) and the knob's 3 ms poll (`knob.c:58`) — and either
one caps an automatic sleep window at a few milliseconds, which defeats it. `CONFIG_PM_ENABLE`
is off (`sdkconfig:1093`) and stays off.

Entering dark: backlight to 0, stop the LVGL tick timer, stop the knob poll timer, arm GPIO
wake on the knob's two pins and on the touch INT, sleep. Leaving: restore both timers,
discard the input that woke it, backlight to 80 %.

The knob is deliberately polled, not interrupt-driven: `GPIO_INTR_DISABLE` at `knob.c:40`,
because the switches bounce and the decoder samples. The wake path is therefore a second,
separate mechanism that exists only while asleep — `gpio_wakeup_enable()` on `BOARD_KNOB_A` /
`BOARD_KNOB_B`, with the polling FSM resuming on wake. **Light-sleep GPIO wake is level
triggered, not edge triggered**, so the resting levels of both pins have to be measured on the
board before the wake level can be chosen. A detent turned while asleep is lost; it wakes the
screen and nothing more, which is the behaviour asked for.

Touch needs no new mechanism: INT on `BOARD_TOUCH_INT` is a real interrupt through the CST816S
driver, and the controller's auto-sleep is already disabled (`ui.c:157`), so it can assert the
pin while the CPU sleeps.

## Wi-Fi and Sonos

Nothing in the Sonos layer holds a socket: every SOAP call opens and closes its own
(`sonos_ctl_http.c`), discovery closes its UDP socket after the window
(`sonos_ctl_ssdp_io.c`), and there is no GENA eventing anywhere. Each command only needs Wi-Fi
to be associated when it runs. `esp_wifi_set_ps()` is never called today; the explicit
`WIFI_PS_MIN_MODEM` belongs with this change so association survives the sleep excursions by
DTIM rather than by luck.

Polling stops while dark — the CPU is asleep. On wake, a light refresh is forced immediately,
and a full sweep as well if the device slept longer than `APP_NAV_FULL_REFRESH_MS`.

## Waking — what the screen says

From wake until the first refresh lands, Now playing shows **Waking up…** where it would
otherwise show *No speakers*. The device has been on a Sonos system all along; claiming there
are no speakers because a poll has not come back yet is wrong, and it is the first thing a
person sees after touching the knob. The choice between the two is a pure decision in the app
layer, host-tested beside the existing visibility rules.

Light sleep keeps RAM, so the room list and the selection survive and the window is short — but
it is not zero: the radio has to come back and the next poll has to land before anything on
screen is current again. The screen says the same thing either way, which is why this is written
once: should the dark level become deep sleep (point 4), the window grows to a full boot and
"Waking up…" covers that too, without a second rule.

## Open — must be settled before implementing

1. **The cable threshold is unmeasured.** Plugged in, the pin reads about 2350 mV. The logging
   exists only because the battery hardware is undocumented: this is a vendor board, the cell's
   chemistry, capacity and charge circuit are not published, and the divider is known to sit on
   the 5 V system rail rather than the cell. Nothing here can be read off a datasheet, so the
   numbers have to come from the board itself. The ring buffer is built —
   `BOARD_POWER_LOG_CAPACITY` 300 samples, dumped by `scripts/testctl.py power log` once the
   cable is back. What is left is the run itself: unplug, wait, replug, read the millivolts
   around the unplug instant. The logging is temporary and leaves with README item 11, the
   battery icon it exists to settle.
2. **`ESP_LOG` to USB Serial/JTAG with no host attached** — measured, and not the hazard it
   looked like. IDF 5.3's `usb_serial_jtag_vfs.c` blocks once for up to `TX_FLUSH_TIMEOUT_US`
   (50 ms) the first time the tx buffer fills, then drops every further character until a host
   reconnects. Hardcoded, no Kconfig, nothing that stalls the state machine.
3. **The knob's resting pin levels** — measured on the board: both rest high on their
   pull-ups, so each wake trigger is low-level.
4. **Light sleep now, deep sleep if the battery run earns it**, decided 2026-11-24. Light sleep
   keeps RAM, so the model, the room list and the selection survive and a wake is milliseconds
   rather than a boot; it is what gets implemented first because it works without knowing
   anything about the cell. Deep sleep is the preferred end state — it is the only level that
   makes an unplugged knob last — and the battery hardware is the thing standing in the way of
   choosing it, so revisit once point 1 has numbers. Two measurements decide: the idle draw in
   light sleep against the cell's real capacity, which says whether light sleep lasts a useful
   evening at all, and the wake latency of a deep-sleep boot — Wi-Fi association plus SSDP
   discovery before any room exists. If that boot stays short enough to sit behind "Waking
   up…", deep sleep wins and item 8's stored uuid is what remembers the room. If it does not,
   light sleep stands.

## Testing

Pure parts under gcc + Unity as the project requires, each test watched failing for the right
reason first: the level decision across both power sources and every threshold, the cable
classifier including its hysteresis, and the waking-versus-empty choice. The sleep entry and
exit itself is not host-testable and is verified on the board: dim at 15 s, dark at 30 s, a
touch and a detent each waking without acting, and the cable rule holding at 5 minutes.
