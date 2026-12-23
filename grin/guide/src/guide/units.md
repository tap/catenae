<!-- Copyright 2026 Timothy Place -->

# What does zero mean?

## What you would naturally write

A mixer offers `/synth/gain` with one float. Our [instrument](../start/instrument.md)
has that address and takes a float. Connect them and pull the mixer's fader
up to 0 dB. The synth goes silent.

The mixer sent zero. To the mixer that means unity gain. To the instrument
it means multiplying every sample by zero. The packet has arrived intact.
A route that checks only the address and signature cannot catch this mistake.

## What it costs on the target

The [catalogue sweep](../../../bench/sweep.md) compared the same 4,096
pairs twice, once by path and once by parameter contract. On x86-64
Linux with GCC 14.2 and `-Os`, the medians were 33.56 µs and 167.27 µs
per pass. The contract test also checks validity and catches one changed
write policy. These are whole-table costs. Neither measures the cost of
converting one fader value.

Run the sweep from the GRIN directory. For each row divide elapsed
nanoseconds by rounds, then take the median of the five repeats.

```sh
sh bench/sweep.sh > /tmp/grin-sweep.csv
grep '^compare_' /tmp/grin-sweep.csv
```

Compare once when binding the panel. Recheck when the published interface
changes. There is no reason to repeat this scan for every audio block.

## How GRIN checks a binding

The [program](../../../tutorial/units.cpp) gives the mixer its own path
and a range from −96 to 0 dB. The controller needs that independent
declaration to detect a mismatch. Deriving a local writer from the synth
is convenient for its presets. Using the synth's own contract as the
controller's expectation would make the test meaningless.

The second comparison changes only the unit to unspecified.

<!-- source: tutorial/units.cpp#compare -->
```cpp
const auto&           synth_gain   = synth::controls[0];
constexpr grin::byte  panel_path[] = "/synth/gain";
const grin::parameter panel{
    {panel_path, sizeof panel_path - 1}, grin::unit::decibels, -96.F, 0.F, 0.F, grin::range_policy::reject, true};
auto unknown  = synth_gain;
unknown.units = grin::unit::unspecified;
if (grin::compare(synth_gain, panel) != grin::compatibility::incompatible
    || grin::compare(synth_gain, unknown) != grin::compatibility::indeterminate) {
    return 1;
}
```

An incompatible pair has a known disagreement. An indeterminate pair is
missing evidence. For automatic binding, require `compatible`. An operator
can still supply an explicit translation when both meanings are known.

We know this panel controls amplitude. Divide decibels by 20 and raise
10 to that power. Put the calculation on the control side. Here the
application rejects gains above unity and maps −96 dB to a small positive
number. A separate mute button would need its own rule.

<!-- source: tutorial/units.cpp#convert -->
```cpp
const auto to_gain = [&panel](float db, float& gain) noexcept {
    if (db < panel.minimum || db > panel.maximum) {
        return false;
    }
    gain = std::pow(10.F, db / 20.F);
    return true;
};
float result = 0.F;
if (!grin::transform(-6.F, synth_gain, to_gain, result) || std::abs(result - 0.501187F) > 0.000001F) {
    return 2;
}
const float saved = result;
if (grin::transform(6.F, synth_gain, to_gain, result) || grin::differs(result, saved)) {
    return 3;
}
```

Run `./build/tutorial/units`. The rejected edit leaves the last good
result in place.

<!-- stdout: units -->
```text
Automatic binding refused. -6 dB maps to 0.501187. +6 dB rejected.
```

Exactly half amplitude is about −6.0206 dB. Try sending 0 dB through the
same conversion. You should get 1, just as the person at the mixer intended.

[Contents](../SUMMARY.md)
