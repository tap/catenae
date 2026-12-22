---
jupytext:
  text_representation:
    extension: .md
    format_name: myst
kernelspec:
  name: python3
  display_name: Python 3
  language: python
---

# GRIN · What does another endpoint cost?

Run beside scale.csv after scale.py. Reproduce the original probe with
run.sh before comparing compilers. These are host observations. The three
algorithms accept the same fixed-width family. A binary table remains useful
for irregular keys where division into digits cannot recover the destination.

```{code-cell} python
import csv
import pathlib
import runpy
import matplotlib.pyplot as plt
rows = list(csv.DictReader(pathlib.Path("scale.csv").read_text().splitlines()))
assert len(rows) == 21
fig, axes = plt.subplots(2, 2, figsize=(10, 7), layout="constrained")
for ax, (key, unit) in zip(axes.flat, [
    ("rodata", "Read-only bytes"), ("last_hit_ns", "Last hit (ns)"),
    ("compile_ms", "Compile time (ms)"), ("compiler_kib", "Compiler peak RSS (KiB)")]):
    for mode in ["linear", "binary", "indexed"]:
        data = [r for r in rows if r["mode"] == mode]
        ax.loglog([int(r["routes"]) for r in data], [float(r[key]) for r in data],
                  marker="o", label=mode)
    ax.set(xlabel="Routes", ylabel=unit)
    ax.grid(alpha=.25)
axes[0,0].legend()
plt.show()
```

The two table lines coincide in read-only storage. The direct index is a
compression of a grammar. An unrestricted path catalogue cannot claim that
saving. Repeat the compile experiment before interpreting small differences.

## How long is a scheduling promise valid?

Here the actual rate is 50 ppm high. One model keeps the original nominal
rate. The other receives a perfect anchor every second. Separately vary arrival
jitter and remove every 97th packet. Lost events have no execution time.

```{code-cell} python
sim = runpy.run_path("../../time-and-events/sim.py")
trace = list(sim["study"]())
lost, late, delivered = sim["schedule"](trace)
assert (lost, late, delivered) == (39,716,3801)
fig, ax = plt.subplots(figsize=(9, 3), layout="constrained")
for col, label in [(2,"Fixed anchor"),(3,"One-second anchors")]:
    ax.plot([r[0]/64 for r in trace], [r[col] for r in trace],label=label)
ax.set(xlabel="Elapsed seconds",ylabel="Signed frame error")
ax.legend()
plt.show()
```

The periodic correction bounds drift in this idealized trace. It cannot
repair the missed admission cutoffs. The partition oracle compares actual
(delivery frame, sequence) pairs across three schedules.

## Do transport boundaries preserve the conversation?

The hosted simulation tests a pair of colliding local IDs, partial writes,
split prefixes, SLIP recovery, and UDP and TCP loopback. It needs permission
to open local sockets. It sends no traffic outside loopback.

```{code-cell} python
runpy.run_path("bridge.py")["checks"]()
```

## Do lower layers agree?

Read original raw results and rerun the independent checks via verify.sh.
The fixed input is a 32-byte frequency message. The packet reader also
walks 32 children. Do not treat these different workloads as a speed ratio.

```{code-cell} python
print(pathlib.Path("../results.txt").read_text())
print(pathlib.Path("../review-minimal/measured.txt").read_text())
```
