# Copyright 2026 Timothy Place and the catenae contributors
"""A printed digest of every figure's data, so that a changed curve is a changed text output.

A committed notebook's figures are PNGs, which are not byte-stable across machines and which a
text comparison cannot read. install() wraps plt.show(): before a figure renders it prints

    [ figure ] <16 hex digits> (<n> arrays)

a hash of the data drawn (each line's points, each collection's offsets, each image's values),
every array rounded to 9 significant digits of its largest magnitude so that noise far below
what is plotted does not register. scripts/notebooks.py check compares these lines with the
committed ones, as it compares every other text output.
"""
from __future__ import annotations

import hashlib

import matplotlib.pyplot as plt
import numpy as np


def _rounded(values) -> np.ndarray:
    a = np.asarray(np.ma.filled(np.ma.asarray(values, dtype=float), np.nan), dtype=float).ravel()
    finite = np.isfinite(a)
    out = a.copy()
    peak = np.max(np.abs(a[finite])) if finite.any() else 0.0
    if peak > 0.0:
        step = 10.0 ** (np.floor(np.log10(peak)) - 8)
        out[finite] = np.round(a[finite] / step) * step + 0.0  # + 0.0 folds -0.0
    return out


def _arrays(figure):
    for axes in figure.get_axes():
        for line in axes.get_lines():
            yield line.get_xydata()
        for collection in axes.collections:
            yield collection.get_offsets()
            values = collection.get_array()
            if values is not None:
                yield values
        for image in axes.get_images():
            yield image.get_array()
        for patch in axes.patches:
            yield patch.get_extents().get_points()


def digest(figure) -> str:
    """The figure's data as 16 hex digits, and how many arrays it hashed."""
    h = hashlib.sha256()
    n = 0
    for values in _arrays(figure):
        r = _rounded(values)
        h.update(str(r.shape).encode())
        h.update(np.where(np.isfinite(r), r, 0.0).tobytes())
        h.update(np.isfinite(r).tobytes())
        n += 1
    return f"{h.hexdigest()[:16]} ({n} arrays)"


_show = plt.show


def _show_with_digest(*args, **kwargs):
    for number in plt.get_fignums():
        print(f"[ figure ] {digest(plt.figure(number))}")
    return _show(*args, **kwargs)


def install() -> None:
    """Every plt.show() prints its figures' digests first."""
    plt.show = _show_with_digest
