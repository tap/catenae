#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""Throwaway evidence for docs/design/cancellers.md, section 11.5.

Runs a command and writes each line it prints to LOG, prefixed with the seconds since the command
started by the host's monotonic clock, so that a test's time on an emulated target is the host's
time between its RUN line and its OK line: the time a CI job spends on it, whatever the target's own
clock says.

    time_lines.py LOG -- COMMAND [ARG...]
"""

import subprocess
import sys
import time


def main() -> int:
    log = sys.argv[1]
    command = sys.argv[sys.argv.index("--") + 1:]
    start = time.monotonic()
    with open(log, "w", encoding="utf-8") as out:
        with subprocess.Popen(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT) as proc:
            assert proc.stdout is not None
            for raw in iter(proc.stdout.readline, b""):
                line = raw.decode("utf-8", "replace").rstrip("\r\n")
                out.write(f"{time.monotonic() - start:10.3f} {line}\n")
                out.flush()
                print(line, flush=True)
            return proc.wait()


if __name__ == "__main__":
    sys.exit(main())
