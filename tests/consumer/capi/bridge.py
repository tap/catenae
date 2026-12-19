# Copyright 2026 Timothy Place
"""The outside library's C ABI through catenae's notebook bridge: loaded by its path and its
prefix, its entries bound from its own manifest, the trim run shipped and made from a number and
the trim behind a line cleared by an event. outside.ItsCAbiRunsFromPython passes when it prints
its line.

    python3 bridge.py CATENAE_ROOT LIBRARY
"""
import pathlib
import sys

sys.path.insert(0, str(pathlib.Path(sys.argv[1]) / "notebooks"))

import numpy as np  # noqa: E402

import catenae_py  # noqa: E402

lib = catenae_py.load(sys.argv[2], prefix="outside_c_")
halved = lib.chain("halved")
ones = np.ones((8, 2), dtype=np.float32)
ok = lib.chains["halved"] == ("float", 2, "float", 2)
ok = ok and bool(np.all(halved.process(ones, block=4) == 0.5))
ok = ok and halved.make(16) == "ok" and bool(np.all(halved.process(ones) == 0.25))
ok = ok and halved.make(65) == "out_of_range"
delayed = lib.chain("delayed")
ok = ok and lib.events == {"delayed": ["clear"]}
ok = ok and bool(np.all(delayed.process(ones)[0] == 0.0)) and bool(np.all(delayed.process(ones)[0] == 0.5))
delayed.send("clear")
ok = ok and bool(np.all(delayed.process(ones)[0] == 0.0))
try:
    halved.send("clear")
    ok = False
except TypeError:
    pass
print(lib)
print(f"OUTSIDE_PY ok={int(ok)}")
sys.exit(0 if ok else 1)
