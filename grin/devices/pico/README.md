<!-- Copyright 2026 Timothy Place -->

# Pico 2 W USB CDC smoke application

The same byte-at-a-time receiver runs behind a host pipe and optional
Pico SDK firmware. Use a dedicated, trusted USB link. SLIP framing and the
connection counter provide no authentication. Keep diagnostics off this port.

## Linux host

```sh
cmake -S grin/devices/pico -B build-board -DGRIN_AUDIT=ON
cmake --build build-board
ctest --test-dir build-board --output-on-failure
```

For the bridge's pseudo-terminal test build the raw stdin/stdout application
with `sh grin/devices/pico/build.sh /tmp/grin-pico`. Run the independent
transcript with `python3 grin/devices/pico/smoke.py /tmp/grin-pico`.
It covers escaped nonces, partial and oversized frames, duplicate and
conflicting writes, range rejection and retained values after reconnect.
The separate C++ test exercises local panel, filter, mute, indicator and
meter operations, including rejection of an invalid second filter field.

## Board trial

With a local Pico SDK including submodules, its toolchain installed and
PICO_SDK_PATH set in the environment, configure a separate build tree.

```sh
cmake -S grin/devices/pico -B build-pico -DGRIN_PICO_FIRMWARE=ON
cmake --build build-pico --target grin_pico
```

The target selects pico2_w. It uses USB standard I/O in raw mode and the
onboard LED. It does not start a Wi-Fi connection. Connect one bridge with
DTR asserted. Reset the board before restarting a bridge whose nonce
counter would repeat. Board reset also restores parameter defaults.
An ordinary controller reconnect keeps revisions and values.

The bridge sends a SLIP-wrapped OSC /grin/connect with type string ,i and
a strictly increasing positive signed 32-bit nonce, then waits for its exact
echo before forwarding any controller traffic. Lower, repeated and zero
nonces produce no reply. After a broken transmission discard a partial frame
using the three bytes DB 00 C0 before the next handshake. Send one request
at a time. Retain each encoded reply until drained. A missing reply requires
a timeout and explicit recovery by the bridge.

The scalar /grin/get and /grin/set paths follow the session convention.
Gain and pan match the mixer fixture. Cutoff and Q are individual targets.
The encoder and meter are read only. A serialized local caller may submit
the filter pair together, update gain from an encoder, feed a measured peak
or change mute. The LED indicates an unmuted connection. The smoke target
does not attach physical controls or acquire audio. It never claims DSP
execution. Request retention covers 16 logical operations, with IDs retired
for the entire session. The receive frame limit is 1,024 bytes. Malformed
input, unauthorized writes and unsupported commands produce no output.

Host checks exercise framing, command handling and state. The SDK build,
USB driver behavior under sustained load, board memory margins, cable
recovery and physical LED still require target verification.
