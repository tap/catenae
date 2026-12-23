<!-- Copyright 2026 Timothy Place -->

# Android and JVM controller trace

This optional, single-client acceptance harness writes gain and pan on a
dedicated test endpoint. Run it with a trusted local bridge and keep any
physical encoder still during the check. It uses the generated
[Mixer setters](../../bindings/generated/Mixer.kt) and the same Controller
class on the JVM and Android. The controller opens IPv4 loopback only.
Each operation has one outstanding reply. The reference peer understands
only these two fixed command and response layouts.

| TCP connection | ID | Method | Value or check |
|---|---:|---|---|
| 1 | 1 | /grin/set | Gain −6 dB |
| 1 | 1 | /grin/set | Same bytes and identical acceptance |
| 1 | 2 | /grin/get | Gain value and revision |
| 2 | 1 | /grin/get | Gain survives reconnect |
| 2 | 2 | /grin/set | Pan 0.25 |
| 2 | 3 | /grin/get | Pan value and revision |

The trace requires positive accepted revisions. On a fresh board both
first writes produce revision 1. A repeated run can start at a later
revision. Every receipt and snapshot is checked against a canonical
OSC message including request ID, address, target, tags, revision, value
and padding. Connect and receive have separate five-second deadlines.
Each complete frame has a four-byte big-endian length and a 1,024-byte
limit. Failure stops the trace without automatic write retries.

## JVM

Start the bridge on the same host first. From the Catenae root with
a JDK and Kotlin compiler supporting fun interfaces, run

```sh
sh grin/devices/controller/run.sh 9710
```

A successful fresh run prints
`PASS gain=-6.0 revision=1 pan=0.25 revision=1`.
A failure exits with a nonzero status.

## Android

For a local unsigned build, use an absolute ANDROID_HOME with platform
android-35, Build Tools 35.0.0 or a compatible BUILD_TOOLS override, a
JDK, kotlinc and zip. The destination must be a new absolute path.

```sh
sh grin/devices/controller/apk.sh /tmp/grin-controller.apk
```

The script builds and aligns an unsigned test APK. It never signs,
installs or starts anything. Use the project's normal test signing and
deployment process on an authorized test phone. Run the ADB server on
the host where the bridge listens. With one authorized test device
connected, the tunnel for the app is

```sh
adb reverse tcp:9710 tcp:9710
```

Open GRIN trace and tap **Run GRIN trace**. Network work is off the UI
thread. Leaving the activity closes the outstanding socket when Android
destroys the activity. The bridge and device remain responsible for
session identity. This fixture has no independent network authentication.
Remove the test tunnel afterward with
`adb reverse --remove tcp:9710`.

The JVM controller passed the [local TCP and serial trace](../README.md).
The Android activity and manifest passed syntax checks. Packaging the APK
and running it on a test phone still require the SDK and device.
