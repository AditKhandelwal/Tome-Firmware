"""Set the reader's clock chip from this computer, and measure how far it drifts.

The reader must be awake and running the clock test firmware (see src/main.cpp).

    python tools/clock.py set      copy this computer's local time to the reader
    python tools/clock.py check    measure the reader's offset and drift since the last set

Results are appended to phase1/clock-drift.log, so drift can be worked out
from checks hours or days apart.

How the offset is measured: on GET, the reader waits for its clock chip's next
whole-second tick and replies at that moment, so the reply means "it is exactly
HH:MM:SS.000 on the reader right now". The offset is that time minus this
computer's time when the reply arrives (USB adds about a millisecond).
Drift is how much that offset changes per day since the last set.
Keep this computer's clock synced to internet time (Windows does by default).
"""

import argparse
import datetime
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from monitor import find_port, open_port  # noqa: E402  (same folder)

LOG = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "phase1", "clock-drift.log")


def wait_for_reply(port, prefix, timeout=3.0):
    """Read lines until one starts with `prefix` (or ERR). Returns (line, arrival time)."""
    deadline = time.time() + timeout
    while time.time() < deadline:
        raw = port.readline()
        now = time.time()
        line = raw.decode("utf-8", "replace").strip()
        if line.startswith(prefix) or line.startswith("ERR"):
            return line, now
    return None, None


def log(text):
    with open(LOG, "a", encoding="utf-8") as f:
        f.write(text + "\n")


def measure(port):
    """Ask the reader for its time at a tick. Returns (offset seconds, reader time) or None."""
    port.reset_input_buffer()
    port.write(b"GET\n")
    line, arrived = wait_for_reply(port, "RTC ")
    if line is None or not line.startswith("RTC ") or "NOTSET" in line:
        print(f"No usable reply from the reader: {line!r}")
        return None
    reader = datetime.datetime.strptime(line[4:], "%Y-%m-%d %H:%M:%S")
    computer = datetime.datetime.fromtimestamp(arrived)
    return (reader - computer).total_seconds(), reader


def cmd_set(port):
    # Send just after this computer's second ticks over, with the new second,
    # so the reader starts that second within a few milliseconds of us.
    time.sleep(1.0 - (time.time() % 1.0))
    now = datetime.datetime.now()
    port.reset_input_buffer()
    port.write(f"SET {now:%Y-%m-%d %H:%M:%S}\n".encode())
    line, _ = wait_for_reply(port, "OK SET")
    print(line)
    if line is None or not line.startswith("OK"):
        return 1
    log(f"SET {now:%Y-%m-%d %H:%M:%S}")
    # The starting offset: drift is measured from here, so any error in the
    # set itself cancels out.
    return cmd_check(port)


def cmd_check(port):
    result = measure(port)
    if result is None:
        return 1
    offset, reader = result
    stamp = datetime.datetime.now()
    log(f"CHECK {stamp:%Y-%m-%d %H:%M:%S.%f} reader={reader:%Y-%m-%d %H:%M:%S} offset_ms={offset * 1000:.0f}")
    print(f"Reader is {offset * 1000:+.0f} ms from this computer")

    # Drift: compare with the first check after the last SET.
    with open(LOG, encoding="utf-8") as f:
        lines = [l.strip() for l in f if l.strip()]
    sets = [i for i, l in enumerate(lines) if l.startswith("SET ")]
    if not sets:
        print("No 'set' recorded yet, so no drift number. Run: python tools/clock.py set")
        return 0
    last_set = sets[-1]
    checks = [l for l in lines[last_set + 1:] if l.startswith("CHECK ")]
    if len(checks) < 2:
        print("This is the starting point. Run 'check' again in a few hours for a drift number.")
        return 0
    first, last = checks[0], checks[-1]
    t0 = datetime.datetime.strptime(first.split()[1] + " " + first.split()[2], "%Y-%m-%d %H:%M:%S.%f")
    t1 = datetime.datetime.strptime(last.split()[1] + " " + last.split()[2], "%Y-%m-%d %H:%M:%S.%f")
    o0 = float(first.split("offset_ms=")[1]) / 1000
    o1 = float(last.split("offset_ms=")[1]) / 1000
    hours = (t1 - t0).total_seconds() / 3600
    if hours < 0.1:
        print("Too soon after the starting point for a drift number.")
        return 0
    ppm = (o1 - o0) / (hours * 3600) * 1e6
    print(f"Over {hours:.1f} h the offset changed by {(o1 - o0) * 1000:+.0f} ms: "
          f"{ppm:+.1f} ppm = {ppm * 0.0864:+.2f} s/day ({'gains' if ppm > 0 else 'loses'} time)")
    return 0


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("command", choices=["set", "check"])
    parser.add_argument("--port", help="serial port (default: find the reader by USB ID)")
    args = parser.parse_args()

    name = args.port or find_port()
    if not name:
        print("Reader not found on USB. Is it plugged in and awake?")
        return 1
    port = open_port(name)
    try:
        return cmd_set(port) if args.command == "set" else cmd_check(port)
    finally:
        port.close()


if __name__ == "__main__":
    sys.exit(main())
