"""Show Tome's serial output from the reader over USB.

Usage:
    python tools/monitor.py              # watch messages until Ctrl+C
    python tools/monitor.py --reset      # restart the reader first, then watch
    python tools/monitor.py --seconds 10 # stop after 10 seconds
    python tools/monitor.py --port COM3  # use a specific port
    python tools/monitor.py --send "PICTURE sleep /tome/images/x.bmp" --seconds 5
                                         # send a command line, then watch the reply

Finds the reader by its Espressif USB ID (303A), and reconnects if the port
drops (for example while the reader restarts).

Why not just pyserial's defaults: on this chip the RTS line is wired to reset.
A plain serial.Serial("COM3") switches RTS on when it opens, which holds the
chip in reset, so nothing is ever printed. This script keeps RTS and DTR off.

Restarting (--reset) does NOT reflash anything: the chip just runs the program
already in flash again from the start.

Needs: pip install pyserial
"""

import argparse
import sys
import time

import serial
from serial.tools import list_ports

ESPRESSIF_VID = 0x303A
BAUD = 115200


def find_port():
    for p in list_ports.comports():
        if p.vid == ESPRESSIF_VID:
            return p.device
    return None


def open_port(name):
    """Open the port with RTS and DTR off, so the chip isn't held in reset."""
    port = serial.Serial()
    port.port = name
    port.baudrate = BAUD
    port.timeout = 0.3
    port.rts = False
    port.dtr = False
    port.open()
    return port


def reset(name):
    """Restart the reader: pulse RTS (wired to the chip's reset line).

    Windows' USB serial driver only sends the new RTS state when DTR is set at
    the same time, so DTR is re-set after each RTS change. esptool does the same.
    """
    port = open_port(name)
    port.rts = True
    port.dtr = port.dtr
    time.sleep(0.2)
    port.rts = False
    port.dtr = port.dtr
    port.close()
    print(f"[reset sent to {name}]")
    time.sleep(0.3)  # let the USB connection drop before reconnecting


def main():
    parser = argparse.ArgumentParser(description="Show Tome's serial output.")
    parser.add_argument("--port", help="serial port, e.g. COM3 (default: find the reader)")
    parser.add_argument("--reset", action="store_true", help="restart the reader first")
    parser.add_argument("--seconds", type=float, help="stop after this many seconds")
    parser.add_argument("--send", action="append", default=[],
                        help="a line to send once connected (repeat for several)")
    args = parser.parse_args()

    name = args.port or find_port()
    if name is None:
        sys.exit("Reader not found. Is it connected? (Xteink's stock firmware turns USB off while asleep.)")

    if args.reset:
        reset(name)

    end = time.time() + args.seconds if args.seconds else None
    port = None
    print(f"[watching {name}, Ctrl+C to stop]")
    try:
        while end is None or time.time() < end:
            if port is None:
                try:
                    port = open_port(name)
                except serial.SerialException:
                    time.sleep(0.1)  # port is gone for now (restarting or unplugged)
                    continue
                for text in args.send:  # sent once, on the first connection
                    port.write((text + "\n").encode("utf-8"))
                    print(f"> {text}", flush=True)
                args.send = []
            try:
                line = port.readline()
            except serial.SerialException:
                print("[connection dropped, waiting for it to come back]")
                port.close()
                port = None
                continue
            if line:
                print(line.decode("utf-8", "replace").rstrip(), flush=True)
    except KeyboardInterrupt:
        pass
    finally:
        if port is not None:
            port.close()


if __name__ == "__main__":
    main()
