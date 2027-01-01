# Copyright 2026 Timothy Place
# summarize.py order_change.txt: for each format and form, the largest amount by which the output passes the
# settled level of either design, a ramp length a column, the changes of one parity and across parity apart.
#   python3 summarize.py order_change.txt > order_change_summary.txt
import re, sys
across = {"1 to 2", "2 to 1", "2 to 3", "3 to 2", "3 to 4", "4 to 3", "7 to 8"}
best = {}
order = []
ramps = []
form = None
for line in open(sys.argv[1]):
    m = re.match(r"^(\w+), (\S+): largest output", line)
    if m:
        form = (m.group(1), m.group(2))
        order.append(form)
        continue
    if form is None or line.startswith("summary"):
        form = None if line.startswith("summary") else form
        continue
    if line.startswith("cut, signal"):
        ramps = line.split()[3:]
        continue
    m = re.match(r"^(high-pass|low-pass) (\S+) Hz, (0\.5|tone)\s+(\d to \d)\s+(.*)$", line)
    if not m:
        continue
    kind = "across" if m.group(4) in across else "one"
    signal = "constant" if m.group(3) == "0.5" else "tone"
    cells = re.findall(r"([-+0-9.e]+)/([-+0-9.e]+)", m.group(5))
    for r, (out, settled) in zip(ramps, cells):
        key = (form, kind, signal, r)
        excess = float(out) - float(settled)
        if key not in best or excess > best[key][0]:
            best[key] = (excess, f"{m.group(1)} {m.group(2)} Hz {m.group(4)}")
print("the largest amount, in full scales, by which the output passes the settled level of either design (0: never), "
      "over the five cuts; the signal is 0.5 or of amplitude 0.5")
for kind in ("across", "one"):
    for signal in ("constant", "tone"):
        print(f"\n{'across parity' if kind == 'across' else 'one parity'}, {signal}; ramp in frames (0: a step)")
        print(f"{'format form':<18}" + "".join(f"{r:>12}" for r in ("0", "64", "1024", "4800", "48000")) + "   worst case")
        for form in order:
            row, worst = "", (0.0, "")
            for r in ("0", "64", "1024", "4800", "48000"):
                v = best.get((form, kind, signal, r))
                if v is None:
                    row += f"{'':>12}"
                    continue
                row += f"{max(v[0], 0.0):>12.3g}"
                if v[0] > worst[0]:
                    worst = (v[0], f"{v[1]}, {r} frames")
            print(f"{form[0] + ' ' + form[1]:<18}{row}   {worst[1]}")
