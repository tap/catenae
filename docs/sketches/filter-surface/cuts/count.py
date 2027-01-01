# Copyright 2026 Timothy Place
# count.py KEY BUILD_DIR TREE [PLUGIN|-] [PATTERN]: the sketch's workloads of a bench build counted with the tree's own
# scripts/icount.py (its execute(): the QEMU plugin's total over the bracketed calls, callgrind's count inside
# catenae_host_counted() on the host). A cut's line is instructions a stereo frame (the total over 100 calls of 64
# frames, divided by 6,400) and its checksum; a designer's line is the instructions of its largest call and its
# mean call over 20 corners.
#   python3 count.py m4f BUILD TREE PLUGIN > counts_m4f.txt     (KEY m4f, PLUGIN the instruction-count plugin)
#   python3 count.py host BUILD TREE > counts_host.txt          (valgrind on PATH)
import importlib.util, pathlib, re, sys
key, build, tree = sys.argv[1:4]
plugin = sys.argv[4] if len(sys.argv) > 4 and sys.argv[4] != "-" else None
only = re.compile(sys.argv[5]) if len(sys.argv) > 5 else None   # a pattern the workload's name must match
sys.dont_write_bytecode = True
spec = importlib.util.spec_from_file_location("icount", pathlib.Path(tree, "scripts/icount.py"))
ic = importlib.util.module_from_spec(spec)
spec.loader.exec_module(ic)
forms = {0: "rest", 1: "ramping", 2: "ramped_biquad at rest", 10: "plain ramping", 11: "bridge ramping",
         12: "direct ramping", 13: "ahead ramping", 14: "direct at rest", 15: "counted at rest", 16: "two stages and a fade"}
rows = []
for b in sorted(pathlib.Path(build, "bench").glob("catenae_icount_*")):
    if b.suffix:
        continue
    m = re.match(r"catenae_icount_cut_(\d)_(\d+)_(\w+?)_(\d)_(\d)$", b.name)
    d = re.match(r"catenae_icount_design_(\d)_(\w+?)_(\d)$", b.name)
    if (not m and not d) or (only and not only.search(b.name)):
        continue
    out, n = ic.execute(key, plugin, str(b))
    done = ic.DONE.search(out)
    if m:
        if key != "host":
            n = int(ic.CALL_MAX.search(out).group(4))
        family, form, s, order, where = int(m[1]), int(m[2]), m[3], int(m[4]), int(m[5])
        rows.append((0, family, form, s, where, order,
                     f"{key:5} {'svf' if family else 'biquad':6} {forms[form]:22} {s:6} order {order} "
                     f"{'in the spec of four sections' if where else 'in the type':28} {n / 6400:9.1f} a frame  checksum {done.group(1)}"))
    else:
        family, s, order = int(d[1]), d[2], int(d[3])
        if key != "host":
            c = ic.CALL_MAX.search(out)
            text = f"largest call {int(c.group(1)):9d}, mean {int(c.group(4)) / int(c.group(3)):11.1f}"
        else:
            text = f"mean {n / 20:11.1f}"
        rows.append((1, family, 0, s, 0, order,
                     f"{key:5} {'svf_design<S, 4>' if family else 'butterworth_design<S, 8>':24} {s:6} order {order}  from_spec(): {text} instructions  checksum {done.group(1)}"))
for r in sorted(rows, key=lambda r: r[:6]):
    print(r[6])
