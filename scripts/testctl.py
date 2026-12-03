#!/usr/bin/env python3
"""Talk to the firmware's test console (components/testctl) over USB Serial/JTAG.

  scripts/testctl.py state                 -> prints "state=idle counter=0"
  scripts/testctl.py track                 -> everything the model holds about Now Playing's room
  scripts/testctl.py rawpos                -> raw GetPositionInfo SOAP response for that room, verbatim (read-only)
  scripts/testctl.py rawtopo               -> raw GetZoneGroupState SOAP response, household-wide, verbatim (read-only)
  scripts/testctl.py knob +3 | knob -1 | tap | door musik | door group | door queue | door volume | group tap <N> | group apply | volume tap group | volume tap room <N> | room toggle | room dismiss | room tap <N> | back | hold | reset | demo | provision demo | power | ping
  scripts/testctl.py playpause | next | prev | stub  -> Now Playing's own transport intents.
                                                         "tap" is the screen's tap, not play/pause:
                                                         on Now Playing it commits whatever the
                                                         current surface means by a tap
  scripts/testctl.py presstest on | presstest off  -> test-only: hand-sets/clears LV_STATE_PRESSED
                                                       on Now Playing's Prev button and (if open)
                                                       the room overlay's first row, so "snap" can
                                                       capture 09-touch-feedback.png's held look
  scripts/testctl.py power log            -> dumps the board_power ring buffer: "t_ms,mv" per line, oldest first
  scripts/testctl.py power drain arm      -> starts an unattended discharge run: erases the drain
                                             partition, arms it, and from then on the knob samples
                                             itself once a second and refuses to sleep or dim while
                                             on battery. Charge, send this, pull the cable, walk
                                             away; plug back in and read it with "power drain"
  scripts/testctl.py power drain clear    -> erases the partition and disarms
  scripts/testctl.py power drain          -> streams the recorded run: "t_ms,mv,on_cable" per line,
                                             oldest first, up to 65536 rows. t_ms restarts where
                                             the knob died and the cable rebooted it; rows after
                                             that break are the recharge. Clear when done reading
  scripts/testctl.py power idle           -> prints "level=lit|dim|dark" (README item 5)
  scripts/testctl.py power cable auto|on|off -> bench override: drive the battery timings without
                                                 unplugging (spec Open item 1 is still unmeasured)
  scripts/testctl.py snap out.png          -> LVGL framebuffer as PNG (needs ffmpeg)
  scripts/testctl.py net forget            -> deletes the stored Wi-Fi ssid/pass from NVS (only
                                               those two keys; the drain log and remembered room
                                               survive); reset the board afterwards to see it

Exit code 0 on a "> ..." reply, 1 on timeout/error. Opens the port only for the call so the
camera capture and other readers can use it between calls."""
import base64, os, re, subprocess, sys, tempfile, time
try:
    import serial
except ImportError:
    sys.exit(f"pyserial is missing for this Python. Install it with:\n"
             f"  {sys.executable} -m pip install pyserial\n"
             "(pip-installed esptool brings it along; a pipx-installed esptool does not.)")

PORT = os.environ.get("KNOB_PORT", "/dev/ttyACM0")
ANSI = re.compile(r"\x1b\[[0-9;]*m")

def open_port():
    s = serial.Serial(PORT, 115200, timeout=0.2)
    s.reset_input_buffer()
    return s

def read_line(s, deadline):
    while time.time() < deadline:
        raw = s.readline()
        if raw:
            return ANSI.sub("", raw.decode(errors="replace")).rstrip("\r\n")
    return None

def command(s, cmd, timeout=3.0):
    s.write((cmd + "\n").encode()); s.flush()
    deadline = time.time() + timeout
    while True:
        line = read_line(s, deadline)
        if line is None: return None
        if line.startswith("> "): return line[2:]

SETTLE_S = float(os.environ.get("KNOB_SETTLE", "0.3"))   # let arc animations (160 ms) finish

def snap(s, out_png, timeout=30.0):
    time.sleep(SETTLE_S)
    s.reset_input_buffer()
    s.write(b"snap\n"); s.flush()
    deadline = time.time() + timeout
    w = h = None; rows = []
    while True:
        line = read_line(s, deadline)
        if line is None: return "timeout during snapshot"
        if line.startswith("> error"): return line[2:]
        if line.startswith("SNAP BEGIN"):
            _, _, w, h, _fmt = line.split(); w, h = int(w), int(h)
        elif line.startswith("S:"):
            try:
                row = base64.b64decode(line[2:].encode("ascii"), validate=True)
            except (ValueError, UnicodeEncodeError):
                return "corrupt row %d (log noise in the stream?)" % len(rows)
            if w and len(row) != w * 2: return "row %d has %d bytes, expected %d" % (len(rows), len(row), w * 2)
            rows.append(row)
        elif line.startswith("SNAP END"):
            if len(line) > len("SNAP END"): print(line.strip())
            break
    if len(rows) != h: return "got %d rows, expected %d" % (len(rows), h)
    raw = tempfile.NamedTemporaryFile(suffix=".raw", delete=False); raw.write(b"".join(rows)); raw.close()
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-f", "rawvideo", "-pix_fmt", "rgb565le",
                    "-s", "%dx%d" % (w, h), "-i", raw.name, out_png], check=True)
    os.unlink(raw.name)
    return None

def rawpos(s, timeout=10.0):
    s.write(b"rawpos\n"); s.flush()
    deadline = time.time() + timeout
    buf = bytearray()
    while True:
        line = read_line(s, deadline)
        if line is None: return None, "timeout during rawpos"
        if line.startswith("> error"): return None, line[2:]
        if line.startswith("RAWPOS BEGIN"):
            continue
        elif line.startswith("D:"):
            try:
                buf += base64.b64decode(line[2:].encode("ascii"), validate=True)
            except (ValueError, UnicodeEncodeError):
                return None, "corrupt chunk (log noise in the stream?)"
        elif line.startswith("RAWPOS END"):
            break
    return bytes(buf), None

def rawtopo(s, timeout=10.0):
    s.write(b"rawtopo\n"); s.flush()
    deadline = time.time() + timeout
    buf = bytearray()
    while True:
        line = read_line(s, deadline)
        if line is None: return None, "timeout during rawtopo"
        if line.startswith("> error"): return None, line[2:]
        if line.startswith("RAWTOPO BEGIN"):
            continue
        elif line.startswith("D:"):
            try:
                buf += base64.b64decode(line[2:].encode("ascii"), validate=True)
            except (ValueError, UnicodeEncodeError):
                return None, "corrupt chunk (log noise in the stream?)"
        elif line.startswith("RAWTOPO END"):
            break
    return bytes(buf), None

def powerlog(s, timeout=5.0):
    s.write(b"power log\n"); s.flush()
    deadline = time.time() + timeout
    rows = []
    while True:
        line = read_line(s, deadline)
        if line is None: return None, "timeout during power log"
        if line.startswith("> error"): return None, line[2:]
        if line.startswith("POWERLOG BEGIN"):
            continue
        elif line.startswith("L:"):
            t_ms, mv = line[2:].split()
            rows.append((int(t_ms), int(mv)))
        elif line.startswith("POWERLOG END"):
            break
    return rows, None

def powerdrain(s, idle_timeout=15.0):
    """Streams the drain partition to stdout, one "t_ms,mv,on_cable" row per record.

    A whole run is 65536 records, so the rows are printed as they arrive rather than collected:
    nothing here holds the dump in memory, and a slow consumer cannot make it look like a
    failure. The timeout is per line, not for the dump as a whole — a transfer that is still
    making progress is never cut off, however long it runs."""
    sys.stdout.reconfigure(line_buffering=True)   # a piped dump must appear as it arrives
    s.write(b"power drain\n"); s.flush()
    while True:
        line = read_line(s, time.time() + idle_timeout)
        if line is None: return "timeout waiting for the next drain line"
        if line.startswith("> error"): return line[2:]
        if line.startswith("POWERDRAIN BEGIN"):
            print("# " + line, file=sys.stderr)
        elif line.startswith("D:"):
            t_ms, mv, flags = line[2:].split()
            print("%d,%d,%d" % (int(t_ms), int(mv), int(flags) & 1))
        elif line.startswith("POWERDRAIN END"):
            return None

def main(argv):
    if len(argv) < 2: print(__doc__); return 2
    verb = argv[1]
    with open_port() as s:
        if verb == "snap":
            err = snap(s, argv[2] if len(argv) > 2 else "snap.png")
            if err: print("error:", err); return 1
            print(argv[2] if len(argv) > 2 else "snap.png"); return 0
        if verb == "power" and len(argv) > 2 and argv[2] == "log":
            rows, err = powerlog(s)
            if err: print("error:", err); return 1
            for t_ms, mv in rows: print("%d,%d" % (t_ms, mv))
            return 0
        if verb == "power" and argv[2:] == ["drain"]:
            err = powerdrain(s)
            if err: print("error:", err); return 1
            return 0
        if verb == "power" and argv[2:3] == ["drain"] and argv[3:] in (["arm"], ["clear"]):
            # Erasing the 512 KB partition takes seconds; the 3 s default would call it a timeout.
            r = command(s, " ".join(argv[1:]), timeout=30.0)
            if r is None: print("error: no reply from", PORT); return 1
            print(r); return 0 if not r.startswith("error") else 1
        if verb == "rawpos":
            data, err = rawpos(s)
            if err: print("error:", err); return 1
            sys.stdout.buffer.write(data); sys.stdout.buffer.write(b"\n"); return 0
        if verb == "rawtopo":
            data, err = rawtopo(s)
            if err: print("error:", err); return 1
            sys.stdout.buffer.write(data); sys.stdout.buffer.write(b"\n"); return 0
        r = command(s, " ".join(argv[1:]))
        if r is None: print("error: no reply from", PORT); return 1
        print(r); return 0 if not r.startswith("error") else 1

if __name__ == "__main__":
    sys.exit(main(sys.argv))
