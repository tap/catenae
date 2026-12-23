<!-- Copyright 2026 Timothy Place -->

# Controller to board trace

[Controller](controller/README.md) · [Board](pico/README.md) · [DSP experiment](../integration/README.md)

Use this test only with a dedicated local controller and an isolated test
board. It changes two targets. The controller reaches the bridge through
IPv4 loopback. The bridge exclusively opens the selected serial port and
exchanges one length-framed TCP command for one SLIP reply. Only gain and
pan get/set operations can cross this bridge. It owns the session handshake.
The nonce detects stale sessions and supplies no authentication. Anyone
able to use this local port can attempt changes. Keep the port private.

## Reproduce without a board

From the repository root on Linux with GCC and Python 3, run

```sh
python3 -B grin/devices/check.py
python3 -B grin/devices/check.py --jvm
```

The second invocation also requires kotlinc and Java. The test builds the
real bridge and the host version of the board receiver in a temporary
directory. A pseudo-terminal exercises the Linux serial path. Reject an
attempt by the controller to send a handshake, split TCP frames, replay a
write, reconnect with a new generation, then read back gain and pan. The
JVM repeats the trace on the same board instance, so both revisions advance
from 1 to 2. The replay consumes no revision. The local run passed on x86-64
with GCC 14.2, OpenJDK 21 and the Kotlin 2.4.0-dev-6891 compiler bundled
with kotlin-jupyter-kernel 0.19.0.944.

## Replace one participant at a time

1. Run the JVM controller against the host bridge. Its code is also used
   by the [Android activity](controller/TraceActivity.kt). Use the Android
   instructions to replace the JVM entry point on a test phone.
2. Repeat the Linux trace on a Pi 5. Build the bridge with
   `sh grin/devices/pi/build.sh /tmp/grin-bridge`. Use a fixed port and the
   ADB server on that host when testing with Android.
3. Connect the Pico 2 W firmware to the Pi, identify the dedicated USB CDC
   device and run `/tmp/grin-bridge /dev/ttyACM0 9710` with the actual device
   name. On a fresh board expect gain −6 dB and pan 0.25 at revision 1.
   Repeat the trace and expect revision 2 for each. Capture the controller
   output, firmware build, board identity, USB disconnects and LED behavior.
   Reset the test board before restarting the bridge so its first nonce is fresh.

The bridge exits on a missing, malformed or mismatched board response.
A timeout leaves execution uncertain. Close the client and reconcile state
before retrying. A TCP client can disconnect without restarting the bridge.
A serial failure requires deliberate recovery. The smoke bridge does not
route arbitrary destinations, relay bundles or make real-time promises.
The separate DSP experiment verifies filter and meter behavior. Live audio,
concurrent physical controls and the complete three-device trace remain
hardware acceptance work.
