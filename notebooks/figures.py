# Copyright 2026 Timothy Place
"""The notebooks' figures: one style, a digest of each figure's data, and the guide's figures.

Every notebook starts with

    figures.install("its_name")

which sets the house style (PLAN.md section 11.1: Santa Fe's colours, the icon's turquoise first,
then terracotta, plum, ochre and sky, on adobe's cream with its brown for ink, the surfaces and inks
of guide/src/figures/steady.svg, recessive axes) and wraps plt.show(). A shown figure carries a digest
of the data drawn in its output's metadata,

    {"catenae": {"digest": "<16 hex digits> (<n> arrays)"}}

a hash of each line's points (a line in data coordinates clipped to its axes' limits, as it is
drawn, so that a point far off the axes, which can be noise that differs from one CPU to another,
does not register), each collection's offsets, segments or paths and values, each
image's values and each patch's outline in its own coordinates, inset axes with their parent's.
A point's x and y are each rounded to 9 significant digits of their own largest magnitude, and any
other array to 9 of its own, so that noise far below what is plotted does not register and a
change on either axis does. A committed figure's PNG is not byte-stable across
machines and a text comparison cannot read it; scripts/notebooks.py check compares the digests
instead, as it compares every printed output, and the reader of the notebook does not see them.

A figure the guide shows is also written as SVG:

    figures.export(fig, "gain_reduction", title="...", description="...")

writes guide/src/figures/<notebook>/gain_reduction.svg, or the same path under the directory
CATENAE_FIGURES names (scripts/notebooks.py points it at a scratch directory and compares or moves
what is written there). The SVG is byte-stable for a given environment (notebooks/requirements.txt
pins it, and the font, Inter, is Ubuntu 24.04's fonts-inter 4.0+ds-1, its glyphs unhinted, since
the layout follows the text's extents), carries its title and a text description for a reader who cannot see it, and draws in the
dark palette where the reader's system asks for a dark scheme. Text drawn in a series colour, a
label beside its curve, is written in that colour's label shade (LABEL), which reaches 4.5:1 in
either scheme, while the curve keeps the colour itself. Every colour in an exported figure
must be the house palette's: export() refuses any other, and refuses what carries no colour of its
own to restyle (black, which matplotlib writes as no fill and the browser fills black, an embedded
image, a hatch), so that dark mode cannot miss one.

The palette was checked with the data-visualisation validator's six checks (OKLab separation under
simulated protanopia and deuteranopia, the normal-vision floor, the lightness band and contrast
against each surface): the first three categorical colours pass on every pair in both modes, so up
to three series may cross freely; the fourth and fifth pass only as neighbours, so the style gives
them a dashed and a dotted line as a second encoding. TIERS is one hue stepped for an ordered
series such as a converter's four profiles, lightest (least) to darkest (most) on the light
surface, and the reverse on the dark one.
"""
from __future__ import annotations

import hashlib
import io
import os
import pathlib
import re
from html import escape

import matplotlib as mpl
import matplotlib.pyplot as plt
import numpy as np
from cycler import cycler

ROOT = pathlib.Path(__file__).resolve().parents[1]

# The inks and surfaces, light and dark: adobe's cream and its brown, as steady.svg's, with a
# hairline for the grid.
SURFACE = "#faf5ec"
INK = "#2b1d14"
INK2 = "#6b5646"
BASE = "#dccfbd"
GRID = "#ede4d6"

# The categorical order: turquoise, terracotta, plum, then ochre and sky with a second encoding.
TURQUOISE, TERRACOTTA, PLUM, OCHRE, SKY = "#1e9a98", "#c4522c", "#7d4a9a", "#a87a0c", "#2f6aa8"
SERIES = (TURQUOISE, TERRACOTTA, PLUM, OCHRE, SKY)
LINESTYLES = ("-", "-", "-", "--", ":")

# An ordered series (super_economy, economy, balanced, transparent): turquoise, least to most.
TIERS = ("#6dbdba", "#2f9f9c", "#1a7a78", "#0d5150")

# Each colour's shade for text, light and dark: a label beside a curve is small type, held to 4.5:1
# where the colour itself, drawn as a line, need not be. Each keeps its colour's OKLCH hue, its
# lightness stepped by 0.001 from the colour's own, toward the ink, to the first that reaches 4.5:1
# on the surface and on the grid (a band's tint), and its chroma where sRGB holds it (the light
# shades of turquoise, ochre and the second tier keep 0.85 to 0.88 of theirs); a colour that
# reaches 4.5:1 already is its own shade. The module refuses to load if one falls short.
LABEL = {
    TURQUOISE: ("#037372", "#22a39f"),
    TERRACOTTA: ("#b24219", "#e2724a"),
    PLUM: ("#7d4a9a", "#a779d1"),
    OCHRE: ("#866003", "#c08c24"),
    SKY: ("#2e69a7", "#5f9be0"),
    TIERS[0]: ("#1a7270", "#539896"),
    TIERS[1]: ("#037371", "#229c9a"),
    TIERS[2]: ("#0a7270", "#5cc2bf"),
    TIERS[3]: ("#0d5150", "#a3e0dd"),
}

# Each light colour and the dark colour that takes its place, by the role it plays.
DARK = {
    SURFACE: ("surface", "#1f1915"),
    INK: ("ink", "#f3ebdf"),
    INK2: ("ink2", "#c4b29e"),
    BASE: ("base", "#4a3d33"),
    GRID: ("grid", "#2d2520"),
    TURQUOISE: ("turquoise", "#22a39f"),
    TERRACOTTA: ("terracotta", "#e2724a"),
    PLUM: ("plum", "#8f62b8"),
    OCHRE: ("ochre", "#c08c24"),
    SKY: ("sky", "#5f9be0"),
    TIERS[0]: ("tier1", "#14605f"),
    TIERS[1]: ("tier2", "#1e9a98"),
    TIERS[2]: ("tier3", "#5cc2bf"),
    TIERS[3]: ("tier4", "#a3e0dd"),
}

def _contrast(a: str, b: str) -> float:
    """WCAG 2's contrast ratio of two colours written #rrggbb."""
    def luminance(colour: str) -> float:
        channels = [int(colour[i:i + 2], 16) / 255.0 for i in (1, 3, 5)]
        r, g, b = (c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4 for c in channels)
        return 0.2126 * r + 0.7152 * g + 0.0722 * b

    high, low = sorted((luminance(a), luminance(b)), reverse=True)
    return (high + 0.05) / (low + 0.05)


for _colour, (_light, _dark) in LABEL.items():
    for _shade, _grounds in ((_light, (SURFACE, GRID)), (_dark, (DARK[SURFACE][1], DARK[GRID][1]))):
        if min(_contrast(_shade, ground) for ground in _grounds) < 4.5:
            raise ValueError(f"{_colour}'s label shade {_shade} is under 4.5:1 on its surface or grid")

FONTS = "Inter, system-ui, -apple-system, 'Segoe UI', sans-serif"

STYLE = {
    "figure.figsize": (8, 3.2),
    "figure.dpi": 96,
    "figure.facecolor": SURFACE,
    "figure.edgecolor": SURFACE,
    "figure.titlesize": 11,
    "figure.constrained_layout.use": True,
    "savefig.facecolor": SURFACE,
    "axes.facecolor": SURFACE,
    "axes.edgecolor": BASE,
    "axes.linewidth": 0.8,
    "axes.grid": True,
    "axes.axisbelow": True,
    "axes.spines.top": False,
    "axes.spines.right": False,
    "axes.titlesize": 11,
    "axes.titleweight": "bold",
    "axes.titlelocation": "left",
    "axes.titlecolor": INK,
    "axes.titlepad": 10,
    "axes.labelsize": 9.5,
    "axes.labelcolor": INK2,
    "axes.prop_cycle": cycler(color=SERIES, linestyle=LINESTYLES),
    "grid.color": GRID,
    "grid.linewidth": 0.8,
    "xtick.color": BASE,
    "ytick.color": BASE,
    "xtick.labelcolor": INK2,
    "ytick.labelcolor": INK2,
    "xtick.labelsize": 9,
    "ytick.labelsize": 9,
    "lines.linewidth": 1.5,
    "lines.markersize": 6,
    "patch.edgecolor": SURFACE,
    "legend.frameon": True,
    "legend.framealpha": 1.0,
    "legend.facecolor": SURFACE,
    "legend.edgecolor": BASE,
    "legend.fontsize": 9,
    "legend.labelcolor": INK2,
    "text.color": INK,
    "font.family": ["Inter", "sans-serif", "DejaVu Sans"],
    "text.hinting": "no_hinting",
    "svg.fonttype": "none",
    "svg.hashsalt": "catenae",
}

_notebook: str | None = None


def _rounded(values) -> np.ndarray:
    a = np.asarray(np.ma.filled(np.ma.asarray(values, dtype=float), np.nan), dtype=float)
    # Points, (x, y) pairs, a column each: a curve whose x runs to 20,000 and whose y to 0.003 keeps
    # its y's digits. Anything else, an image's values among them, is rounded as one array.
    columns = a if a.ndim == 2 and a.shape[1] == 2 else a.reshape(-1, 1)
    out = columns.copy()
    for j in range(columns.shape[1]):
        column = columns[:, j]
        finite = np.isfinite(column)
        peak = np.max(np.abs(column[finite])) if finite.any() else 0.0
        if peak > 0.0:
            step = 10.0 ** (np.floor(np.log10(peak)) - 8)
            out[finite, j] = np.round(column[finite] / step) * step + 0.0  # + 0.0 folds -0.0
    return out.ravel()


def _axes(axes):
    yield axes
    for child in getattr(axes, "child_axes", []):
        yield from _axes(child)


def _drawn(line, axes) -> np.ndarray:
    """A line's points as its axes draw them: in data coordinates, each clipped to the axes' limits.
    A point past them is not drawn, and one far past them can be the arithmetic's noise (a response
    in dB where the filter's true value is below the sum's rounding), which differs with a CPU's
    vector paths; inside the limits a point is its own value, bit for bit."""
    xy = np.ma.filled(np.ma.asarray(line.get_xydata(), dtype=float), np.nan)
    if line.get_transform() is axes.transData and xy.ndim == 2 and xy.shape[1] == 2:
        for column, limits in ((0, axes.get_xlim()), (1, axes.get_ylim())):
            xy[:, column] = np.clip(xy[:, column], min(limits), max(limits))
    return xy


def _arrays(figure):
    for parent in figure.get_axes():
        for axes in _axes(parent):
            for line in axes.get_lines():
                yield _drawn(line, axes)
            for collection in axes.collections:
                yield collection.get_offsets()
                if hasattr(collection, "get_segments"):
                    yield from collection.get_segments()
                else:
                    yield from (path.vertices for path in collection.get_paths())
                values = collection.get_array()
                if values is not None:
                    yield values
            for image in axes.get_images():
                yield image.get_array()
            for patch in axes.patches:
                yield patch.get_path().transformed(patch.get_patch_transform()).vertices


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


def _show(*args, **kwargs):
    """Displays each open figure with its digest in the output's metadata, then closes it."""
    from IPython.display import display

    for number in plt.get_fignums():
        figure = plt.figure(number)
        display(figure, metadata={"catenae": {"digest": digest(figure)}})
        plt.close(figure)


def install(notebook: str) -> None:
    """The house style, and every plt.show() a display that carries its figures' digests."""
    global _notebook
    if not re.fullmatch(r"[a-z0-9_]+", notebook):
        raise ValueError(f"a notebook's name is its file's stem: {notebook!r}")
    _notebook = notebook
    mpl.rcParams.update(STYLE)
    plt.show = _show


def mark_x(axes, x: float, label: str | None = None, *, top: bool = True) -> None:
    """A reference on the x axis (an edge, a corner, a moment), dotted in the secondary ink."""
    axes.axvline(x, color=INK2, linestyle=":", linewidth=1.0)
    if label:
        y = 1.0 if top else 0.0
        axes.annotate(label, (x, y), xycoords=("data", "axes fraction"), xytext=(3, -3 if top else 3),
                      textcoords="offset points", ha="left", va="top" if top else "bottom", color=INK2, fontsize=8.5)


def mark_y(axes, y: float, label: str | None = None, *, right: bool = True) -> None:
    """A reference on the y axis (a ceiling, a threshold, a target), dotted in the secondary ink,
    its label above the line at the right edge, or at the left where the data is at the right."""
    axes.axhline(y, color=INK2, linestyle=":", linewidth=1.0)
    if label:
        axes.annotate(label, (1.0 if right else 0.0, y), xycoords=("axes fraction", "data"),
                      xytext=(-3 if right else 3, 3), textcoords="offset points", ha="right" if right else "left",
                      va="bottom", color=INK2, fontsize=8.5)


def band(axes, lo: float, hi: float, *, axis: str = "y", label: str | None = None) -> None:
    """A tolerance or a passband, shaded in the grid's colour behind the data."""
    span = axes.axhspan if axis == "y" else axes.axvspan
    span(lo, hi, color=GRID, zorder=0, label=label)


def milliseconds(axes, rate: float) -> None:
    """A second scale on the top edge: the same times, counted in frames, in ms at `rate`."""
    top = axes.secondary_xaxis("top", functions=(lambda n: n * 1000.0 / rate, lambda ms: ms * rate / 1000.0))
    top.set_xlabel(f"ms at {rate / 1000.0:g} kHz")
    top.spines["top"].set_visible(False)


def kilohertz(axes, rate: float) -> None:
    """A second scale on the top edge: the same frequencies, cycles per sample, in kHz at `rate`."""
    top = axes.secondary_xaxis("top", functions=(lambda f: f * rate / 1000.0, lambda k: k * 1000.0 / rate))
    top.set_xlabel(f"kHz at {rate / 1000.0:g} kHz")
    top.spines["top"].set_visible(False)


_COLOUR = re.compile(r"\b(fill|stroke|color|stop-color): ?(#[0-9a-fA-F]{6})\b")
_FONT = re.compile(r"font-family: [^;\"]*")
_CLIP = re.compile(r"(\s*)<clipPath id=\"(p[0-9a-f]+)\">(.*?)</clipPath>", re.S)
_CLIP_ID = re.compile(r"(url\(#|<clipPath id=\")(p[0-9a-f]+)")


def _clip_ids(svg: str) -> str:
    """Each clip path named by a hash of what it writes. matplotlib hashes its rectangle at full
    precision, whose last bits a layout can move from one run to the next while the rectangle it
    writes stays the same, so one drawing would be more than one file."""
    names = {m.group(2): "p" + hashlib.sha256(m.group(3).encode()).hexdigest()[:10] for m in _CLIP.finditer(svg)}
    svg = _CLIP_ID.sub(lambda m: m.group(1) + names.get(m.group(2), m.group(2)), svg)
    seen = set()

    def once(match: re.Match) -> str:
        if match.group(2) in seen:
            return ""
        seen.add(match.group(2))
        return match.group(0)

    return _CLIP.sub(once, svg)


_HIDDEN = re.compile(r"<defs>.*?</defs>|<clipPath\b.*?</clipPath>", re.S)
_TEXT = re.compile(r"<text\b([^>]*)>(.*?)</text>", re.S)
_DRAWN = re.compile(r"<(?:path|use|rect|circle|ellipse|polygon|polyline|line|tspan)\b([^>]*)>")
_STYLE = re.compile(r'style="([^"]*)"')


def _uncoloured(svg: str) -> list[str]:
    """What the SVG draws with no colour of its own to restyle. matplotlib writes black as no fill,
    which the browser fills black on either surface; an image or a hatch keeps its own pixels or
    colour. A definition (a marker's or a glyph's shape) and a clip are not drawn: what uses them
    carries the colour."""
    body = _HIDDEN.sub("", svg)
    found = [tag for tag in ("<image", "<pattern") if tag in svg]

    def coloured(attributes: str) -> bool:
        style = _STYLE.search(attributes)
        return bool(style) and ("fill:" in style.group(1) or "fill-opacity: 0" in style.group(1))

    for text in _TEXT.finditer(body):
        if "<tspan" not in text.group(2) and not coloured(text.group(1)):
            found.append(text.group(0)[:80])
    found += [m.group(0)[:80] for m in _DRAWN.finditer(body) if not coloured(m.group(1))]
    return found


_TEXT_TAG = re.compile(r"<(?:text|tspan)\b[^>]*>")
_FILL_VAR = re.compile(r"fill: var\(--([a-z0-9]+), (#[0-9a-f]{6})\)")


def _restyle(svg: str) -> str:
    """Each palette colour a custom property with its light value as the fallback, text in a series
    colour its label shade, the font stack the reader's own, and the dark values where the reader's
    system asks for them."""
    unknown = set()

    def var(match: re.Match) -> str:
        prop, colour = match.group(1), match.group(2).lower()
        if colour not in DARK:
            unknown.add(colour)
            return match.group(0)
        return f"{prop}: var(--{DARK[colour][0]}, {colour})"

    svg = _COLOUR.sub(var, svg)
    if unknown:
        raise ValueError(f"colours outside the house palette: {', '.join(sorted(unknown))}")

    def label(match: re.Match) -> str:
        colour = match.group(2)
        if colour not in LABEL:
            return match.group(0)
        return f"fill: var(--{match.group(1)}-label, {LABEL[colour][0]})"

    svg = _TEXT_TAG.sub(lambda tag: _FILL_VAR.sub(label, tag.group(0)), svg)
    svg = _FONT.sub(f"font-family: {FONTS}", svg)
    light = " ".join([f"--{name}: {colour};" for colour, (name, _) in DARK.items()]
                     + [f"--{DARK[colour][0]}-label: {shades[0]};" for colour, shades in LABEL.items()])
    dark = " ".join([f"--{name}: {value};" for name, value in DARK.values()]
                    + [f"--{DARK[colour][0]}-label: {shades[1]};" for colour, shades in LABEL.items()])
    style = (f"<style type=\"text/css\">svg {{ {light} }}\n"
             f"  @media (prefers-color-scheme: dark) {{ svg {{ {dark} }} }}</style>")
    return svg.replace("<style type=\"text/css\">", style + "\n  <style type=\"text/css\">", 1)


def export(figure, name: str, *, title: str, description: str):
    """Writes the figure as the guide's guide/src/figures/<notebook>/<name>.svg, and returns it."""
    if _notebook is None:
        raise RuntimeError("figures.install(notebook) comes first")
    if not re.fullmatch(r"[a-z0-9_]+", name):
        raise ValueError(f"a figure's name is lower case, digits and underscores: {name!r}")
    buffer = io.BytesIO()
    figure.savefig(buffer, format="svg", bbox_inches="tight", pad_inches=0.12, metadata={"Date": None, "Creator": None, "Format": None, "Type": None})
    svg = buffer.getvalue().decode("utf-8")
    uncoloured = _uncoloured(svg)
    if uncoloured:
        raise ValueError(f"drawn with no house colour, so dark mode would miss it: {uncoloured[:3]}")
    svg = _clip_ids(_restyle(svg))
    head, rest = svg.split("<svg ", 1)
    opening, body = rest.split(">", 1)
    svg = (f"{head}<!-- Drawn by notebooks/{_notebook}.ipynb: "
           f"scripts/notebooks.py execute {_notebook} draws it again. -->\n"
           f"<svg role=\"img\" aria-labelledby=\"title desc\" {opening}>\n"
           f" <title id=\"title\">{escape(title)}</title>\n"
           f" <desc id=\"desc\">{escape(description)}</desc>{body}")
    directory = pathlib.Path(os.environ.get("CATENAE_FIGURES", ROOT / "guide" / "src" / "figures")) / _notebook
    directory.mkdir(parents=True, exist_ok=True)
    (directory / f"{name}.svg").write_text(svg, encoding="utf-8")
    return figure
