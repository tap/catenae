<!-- Copyright 2026 Timothy Place -->

# Which sample owns the change?

## What you would naturally write

A network callback puts the latest gain in a shared variable. The audio
callback reads it at the start of each block. Now change the block size.
Which sample hears the new value? Even an atomic load can only tell you
what was there at the instant of the load. A second edit can also replace
the first before the next read.

Give each edit a frame number and deliver all edits for the interval from
the first frame of the block up to, but excluding, the next block's start.
That assigns an edit on a boundary to exactly one block.

## What it costs on the target

A sorted array makes playback simple. Preparing that array can be expensive
when dates arrive out of order. In the [window sweep](../../../bench/sweep.md)
a batch of 128 events took a median 669 ns in ascending order and 10,104 ns
in descending order on x86-64 Linux with GCC 14.2 at `-Os`. The reverse
case moves 8,128 entries. Each batch also resets the window and checks the
result. These timings say nothing about network jitter or device cycles.

```sh
sh bench/sweep.sh > /tmp/grin-sweep.csv
grep 'event' /tmp/grin-sweep.csv
```

Allow time to prepare the worst order you admit. Decide what to do when
preparation misses a deadline. In this [example](../../../tutorial/time.cpp)
any scheduling failure stops the run.

## How GRIN dates and delivers events

The application maps a timestamp to frame zero in epoch 7. It supplies
the sample rate, a last valid observation frame of 200 and an arrival at
frame 3. Both messages arrive together.

<!-- source: tutorial/time.cpp#clocks -->
```cpp
constexpr grin::time_tag base = grin::time_tag{100} << 32U;
constexpr grin::mapping  map{base, {0, 7}, 48000, 200};
constexpr grin::arrival  arrived{3, 7};
constexpr auto           live  = grin::at(grin::immediate, map, arrived, 64);
constexpr auto           dated = grin::at(base + (grin::time_tag{1} << 23U), map, arrived, 64);
static_assert(live.code == grin::timing::ok && live.due.frame == 67);
static_assert(dated.code == grin::timing::ok && dated.due.frame == 94);
```

* Immediate means arrival plus the chosen latency. Here 3 + 64 gives 67.
* The dated message is 2²³ ticks after the anchor. One second has 2³²
  ticks. At 48 kHz, 1/512 second spans 93.75 frames. Round up to 94 so
  the edit never plays early. Adding 64 again would make the edit late.

One owner prepares the window for frames 64 through 127. It commits the
later event first. The two payloads identify the edits. You can also pass a
payload already in the window. GRIN copies its value before moving any
entries. After insertion the old slot may hold a different event.
See [API-2](../../../audits/public-api.md).

<!-- source: tutorial/time.cpp#prepare -->
```cpp
using timeline = grin::window<grin::word, 2, 0>;
timeline queue{};
queue.pending.start  = {64, 7};
queue.pending.frames = 64;
timeline::plan plan{};
if (queue.commit(dated.due, 0, 2) != grin::timing::ok || queue.commit(live.due, 0, 1) != grin::timing::ok
    || queue.seal(plan) != grin::timing::ok) {
    return 1;
}
```

The visitor receives offsets within the requested block. Subtract 64 from
each due frame to get 3 and 30. After a clock reset the frame numbers can
repeat. Changing the epoch prevents replaying the old plan.

<!-- source: tutorial/time.cpp#play -->
```cpp
unsigned   calls = 0;
unsigned   offsets[2]{};
const auto apply = [&](grin::word offset, grin::word event) noexcept {
    if (calls < 2 && event == calls + 1U) {
        offsets[calls] = offset;
    }
    ++calls;
};
if (timeline::visit(plan, {64, 7}, 64, apply) != grin::timing::ok || calls != 2 || offsets[0] != 3
    || offsets[1] != 30) {
    return 2;
}
if (timeline::visit(plan, {64, 8}, 64, apply) != grin::timing::stale || calls != 2) {
    return 3;
}
```

Run `./build/tutorial/time` from the GRIN directory.

<!-- stdout: time -->
```text
Frames 67 and 94. Block offsets 3 and 30. Old plan refused after reset.
```

Sealing copies the plan. An application using two threads still needs a
safe handoff and must keep that copy immutable while the reader uses it.
The application also owns clock synchronization and NTP era selection.
Try the [audible example](../start/schedule.md) or see how the
[Catenae integration](../../../integration/README.md) combines event sources.

[Contents](../SUMMARY.md)
