#!/usr/bin/env bash
# Sends this computer's time to the board over USB, without restarting it.
# Usage: scripts/set_time.sh [port]
set -euo pipefail

usage="Usage: $0 [port]"
if (($# > 1)); then
    echo "$usage" >&2
    exit 2
fi

port=${1:-}
if [[ -z $port ]]; then
    if [[ $(uname -s) == Darwin ]]; then
        pattern='/dev/cu.usbmodem*'
    else
        pattern='/dev/ttyACM*'
    fi
    ports=()
    for candidate in $pattern; do
        [[ -e $candidate ]] && ports+=("$candidate")
    done
    if ((${#ports[@]} == 0)); then
        echo "No board found ($pattern). Connect it or give the port." >&2
        exit 2
    fi
    if ((${#ports[@]} > 1)); then
        echo "Several ports found; give the one of the board. $usage" >&2
        printf '  %s\n' "${ports[@]}" >&2
        exit 2
    fi
    port=${ports[0]}
fi

exec python3 -I - "$port" <<'PYTHON'
import os
import select
import sys
import termios
import time

ANSWERS = {
    b"TIME OK": (0, "The board's clock is set to this computer's time."),
    b"TIME NTP": (0, "The board already has network time; nothing was changed."),
    b"TIME INVALID": (1, "The board rejected the time; check this computer's clock."),
}


def open_port(path):
    """Opens the port without any DTR/RTS change that could reset the board.

    The system raises both lines on open, which an ESP32-S3 ignores. Lowering
    them one by one on close can pass through the reset state (RTS without DTR),
    so HUPCL is cleared and they are left alone.
    """
    fd = os.open(path, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
    iflag, oflag, cflag, lflag, ispeed, ospeed, cc = termios.tcgetattr(fd)
    cflag = (cflag & ~termios.HUPCL) | termios.CLOCAL | termios.CREAD
    termios.tcsetattr(fd, termios.TCSANOW, [0, 0, cflag, 0, ispeed, ospeed, cc])
    return fd


def read_for(fd, seconds):
    """Yields what arrives within the given time."""
    end = time.monotonic() + seconds
    while (left := end - time.monotonic()) > 0:
        if select.select([fd], [], [], left)[0]:
            data = os.read(fd, 256)
            if not data:
                raise OSError("port closed")
            yield data


def send_time(fd):
    # Old log output may hold the answer to an earlier run.
    for _ in read_for(fd, 0.2):
        pass
    # The first newline ends whatever half line the board may have received.
    os.write(fd, b"\nTIME %.3f\n" % time.time())
    pending = b""
    for data in read_for(fd, 3):
        *lines, pending = (pending + data).split(b"\n")
        for line in lines:
            answer = ANSWERS.get(line.rstrip(b"\r"))
            if answer:
                return answer
    return 1, "No answer from the board within 3 s."


def main():
    path = sys.argv[1]
    try:
        fd = open_port(path)
        try:
            status, message = send_time(fd)
        finally:
            os.close(fd)
    except (OSError, termios.error) as error:
        status, message = 1, f"Cannot use {path}: {error}"
    print(message, file=sys.stderr if status else sys.stdout)
    return status


sys.exit(main())
PYTHON
