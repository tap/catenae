<!-- Copyright 2026 Timothy Place -->

# P8 · Hosted OSCQuery and discovery

[Raw results](hosted.csv) · [Runner](hosted.py) · [Hosted profile](../hosted/README.md)

Run in the checkout root with Python 3.11 or newer, GCC, IPv4 loopback
and multicast support. No LAN-facing interface or external peer is needed.

```sh
python3 -m venv /tmp/p8
/tmp/p8/bin/python -m pip install -r grin/hosted/requirements.txt
/tmp/p8/bin/python -B -m grin.bench.hosted > /tmp/p8.csv
```

This record used Linux x86-64 on a shared AMD EPYC 9V74, CPython 3.12.16,
aiohttp 3.14.5, yarl 1.25.1, zeroconf 0.154.1 and ifaddr 0.2.0. GCC 14.2.0
built the C ABI library with C++17, -Os, -shared, -fPIC, no exceptions and
no RTTI. The hosted query operates on metadata. Loading the library, creating
servers and building the catalogue are outside the timed operations. Record
source and measurements together. Review any new run before updating this file.

## Matched work

All three HTTP cases use aiohttp at both ends on one asyncio loop, the same
allow predicate, the same two-parameter snapshot and a persistent connection.
Each requests /channel/1/gain with alternating 0 and −6 dB values. The timer
includes the client call, socket round trip, response generation and JSON
parsing. After timing, the runner checks every field and semantic compatibility.
Separate untimed requests verify byte-identical response bodies for both
values. A mismatch or missing provider fails the run.

- **Empty** selects one of two pre-encoded replies by snapshot value. This
  gives the HTTP and JSON parsing cost for the same response sizes.
- **Direct** builds and encodes the known gain node for every request. Its
  client reads a complete body from a trusted fixture. It has one exact route.
- **GRIN** uses the hosted server and client. It materializes the catalogue tree
  from the current values, dispatches the requested path, checks sizes and
  validates the returned object and address. The observed difference includes
  all of these choices. No individual cause was isolated.

The run rotates order over three trials. Request 0 opens the connection.
The warm sample pools requests 1–100 of each trial. P95 is the 285th
smallest warm duration. No timer subtraction or outlier rejection is used.

| Path | Median first GET (µs, n=3) | Warm median (µs, n=300) | Warm P95 (µs) |
|---|---:|---:|---:|
| Empty | 2,522 | 172 | 492 |
| Direct | 694 | 171 | 466 |
| GRIN | 1,387 | 233 | 536 |

For this fixture the difference of warm medians was 62 µs. Both JSON bodies
were small, at 243 and 244 bytes respectively. The empty path's slightly
higher median than direct and the wide variation in first requests show
that this host cannot resolve small timing differences reliably.

## DNS-SD

Each nonempty implementation advertises its bound port on 127.0.0.1 over
_oscjson._tcp.local. and browses with a second zeroconf instance. The
direct browser watches only the known name. GRIN collects a bounded set of
candidates. Both verify the advertised name, port and address. Measured
time includes registration, announcement, the same fixed 2.5 s collection
interval, resolution and browser shutdown. Provider withdrawal follows timing.

| Browser | Trial 1 (s) | Trial 2 (s) | Trial 3 (s) |
|---|---:|---:|---:|
| Direct | 4.120 | 4.263 | 4.175 |
| GRIN | 4.158 | 4.180 | 4.174 |

The discovery timer is dominated by protocol waits. These samples give
neither an estimate of first discovery latency nor a stable ranking. Results
cover one local deployment, one query path and one visible provider. Test
real network contention, service churn, larger catalogues and concurrent
client loads separately. No worst-case execution, memory or timing ceiling
is established here.
