# About this guide

This guide explains why catenae is shaped the way it is, how to use it, and how to write a
stage for it. It is written for one reader: an experienced software engineer who has not
worked on embedded hardware. The site also publishes
[a PDF of this guide](catenae-guide.pdf).

If that is you, some of catenae will look strange at first. It has no heap and no
exceptions. What a stage is configured with, what it remembers and what a call needs are
three separate things. A chain is a type you write, not an object you build at run time.
None of this is taste. Each part answers a constraint that a desktop machine never shows
you, and an embedded engineer meets every day.

If you would rather hear something first, start with
[Getting started](getting_started/first_sound.md): five short pages that take you from a
clone to a bassline through your sound card, with
[a PDF of their own](catenae-getting-started.pdf). Come back here for the why.

## The shape of a chapter

Every chapter has three steps and nothing else:

1. **What you would naturally write.** The code a capable engineer writes first, on a
   machine with plenty of memory and a forgiving scheduler.
2. **What it costs on the target.** The cost is measured, and the number comes with the
   command that reproduces it. A number you cannot reproduce is not in this guide.
3. **What catenae does instead.** Shown as code that compiles.

The order matters. A rule such as "no heap" is easy to state and hard to believe until you
have seen what the alternative costs on a small processor. Once the constraint is visible,
the library's answer to it stops looking strange.

## The chapters

The map below shows the parts these chapters explain: a chain of stages, a junction, a
mailbox, and a stage's configuration, state and workspace. Beside each part, in italics, is
the chapter that explains it.

![A map of the library's parts, each with its chapter in italics: two chains of stages joined by a junction, a mailbox from a control thread, and a stage's configuration, state and workspace.](figures/library_map.svg)

Each chapter was written as the code it describes landed, and every one in the list below
is in the guide today. Each one shows a constraint:

- **Where memory lives.** Flash, RAM and the stack, and why there is no heap. It leads to
  configuration, state and workspace.
- **The audio callback.** A deadline every buffer, in which nothing may fail, wait or
  allocate.
- **What arithmetic costs.** A floating-point unit that has no `double`, and fixed point
  and where its binary point is.
- **Stages and chains.** A mistake that should not survive compilation.
- **Rate and latency.** A stream that changes rate, and a dry path that must line up with
  a wet one.
- **Bursts and buffering.** A callback that must return as many frames as it was given,
  around a segmented stage.
- **Threads and clocks.** Two call sites that cannot share a lock. It leads to junctions
  and mailboxes.
- **Measuring.** A cost that is not measured is not known.
- **Writing a stage.** The contract a stage keeps, and the tests that hold it to it.

The contents list other pages between these. Each takes one subject, such as filters,
meters or the converters.

## Companion libraries

catenae stops at the operations audio systems share: filters, rate conversion, transforms,
meters, and the chains and junctions that carry them. A subject of its own lives in a
companion library, which catenae's maintainer keeps beside it. Each one is built on
catenae's public surface alone, and catenae needs none of them.

| Companion library | Its subject |
|---|---|
| [catedyn](https://github.com/tap/catedyn) | Dynamics: a compressor, a look-ahead limiter, an expander, a gate, a leveler, a multiband compressor and a broadcast chain. |
| [cat-af](https://github.com/tap/cat-af) | Adaptive cancellation, of echo and of feedback. |
| [catinuum](https://github.com/tap/catinuum) | Pitch and time. So far it has a pitch detector, which is an analyzer. |
| [cateq](https://github.com/tap/Cateq) | Equalizers. Nothing of it is built yet. |

A library of your own has the same way in, and no other.
[A library built on catenae](api/outside_contract.html) says what a build offers its author.

## Every listing is compiled

No code in this guide is typed into a page. Every listing is included from an example
that the build compiles and the test battery runs, so a listing that stops compiling, or
stops doing what the page says, fails the build before it reaches you.

This is the first one. It checks that the headers a program was compiled against match the
compiled core it linked: `CATENAE_VERSION` is the number in the headers, and
`catenae::version()` returns the number the compiled core was built with.

```cpp
{{#include ../../examples/print_version.cpp:check}}
```

If the two differ, the program was built against one catenae and linked with another, and
the example reports it.

## What this guide assumes, and where the rest is

The guide assumes you know C++ and what a filter is. It does not teach signal processing.
The words it uses in a fixed sense, such as frame, stage and design, are in the
[glossary](glossary.md).

It also does not list what each header promises. That is the job of
[the reference](api/index.html), on this same site, which documents each header's contract.
If you already work on embedded hardware, the reference is likely the faster way in: this
guide spends its time on constraints you already know.
