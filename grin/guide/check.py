#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""Check the GRIN book against its programs. Optionally render a standalone copy."""
import argparse
import math
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import tempfile
import textwrap
import wave

BOOK = Path(__file__).resolve().parent
SRC = BOOK / "src"
ROOT = BOOK.parent
SNIPPET = re.compile(
    r"^<!-- source: (tutorial/[\w.]+)#(\w+) -->\n```cpp\n(.*?)^```$", re.M | re.S
)
TRANSCRIPT = re.compile(r"^<!-- stdout: (\w+) -->\n```text\n(.*?)^```$", re.M | re.S)
LINK = re.compile(r"(\[[^]]+\]\()([^\s)]+)(\))")
URL = os.getenv("GRIN_SOURCE_URL", "https://github.com/tap/catenae/blob/OSC/grin").rstrip("/")


def require(test, message):
    if not test:
        raise SystemExit(message)


def read(path):
    return path.read_text(encoding="utf-8")


def snippet(match):
    source, anchor, _ = match.groups()
    found = re.findall(
        rf"^ *// ANCHOR: {anchor}\n(.*?)^ *// ANCHOR_END: {anchor}$",
        read(ROOT / source), re.M | re.S,
    )
    require(len(found) == 1 and found[0].strip(), f"Check {source}#{anchor}")
    return f"<!-- source: {source}#{anchor} -->\n```cpp\n{textwrap.dedent(found[0])}```"


def destination(page, link):
    path, _, fragment = link.partition("#")
    target = (page.parent / path).resolve() if path else page
    require(target.is_relative_to(ROOT) and target.is_file(), f"{page}: bad link {link}")
    if fragment:
        headings = re.findall(r"^#+ (.+)$", read(target), re.M)
        require(any(h.lower().replace(" ", "-") == fragment for h in headings),
                f"{page}: missing heading {link}")
    return target


def check_pages(refresh):
    pages = set(SRC.rglob("*.md"))
    summary = SRC / "SUMMARY.md"
    listed = [destination(summary, m[2]) for m in LINK.finditer(read(summary))]
    require(set(listed) == pages - {summary} and len(listed) == len(pages) - 1,
            "List each page once in SUMMARY.md")
    programs = {p.stem for p in (ROOT / "tutorial").glob("*.cpp")}
    examples = {}
    count = 0
    for page in sorted(pages):
        source = read(page)
        revised = SNIPPET.sub(snippet, source)
        if refresh and revised != source:
            page.write_text(revised, encoding="utf-8")
            source = revised
        require(source == revised, f"{page}: stale C++ excerpt, run with --refresh")
        for link in LINK.finditer(source):
            destination(page, link[2])
        if page.parent == SRC:
            continue
        n = len(SNIPPET.findall(source))
        require(n and n == source.count("```cpp") == source.count("<!-- source:"),
                f"{page}: every C++ excerpt needs a source marker")
        count += n
        if page.parent.name == "start":
            prose = re.sub(r"^```.*?^```$|<!--.*?-->", "", source, flags=re.S | re.M)
            require(len(prose.split()) <= 600, f"{page}: keep the lesson under 600 words")
        else:
            headings = re.findall(r"^## (.+)$", source, re.M)
            require(len(headings) == 3 and headings[:2] == [
                "What you would naturally write", "What it costs on the target",
            ] and headings[2].startswith("How GRIN "), f"{page}: check Guide headings")
        found = TRANSCRIPT.findall(source)
        require(len(found) == 1 and found[0][0] == page.stem and page.stem not in examples,
                f"{page}: expected one unique program transcript")
        require(f"tutorial/{page.stem}.cpp)" in source, f"{page}: link to the complete program")
        examples[page.stem] = found[0][1]
    require(examples.keys() == programs, f"Unmatched programs: {examples.keys() ^ programs}")
    print(f"Checked {len(examples)} chapters, {count} C++ excerpts and local links.")
    return examples


def check_wave(path):
    with wave.open(str(path), "rb") as wav:
        require((wav.getnchannels(), wav.getsampwidth(), wav.getframerate(), wav.getnframes())
                == (1, 2, 48000, 48000), "Expected one second of mono 16-bit PCM at 48 kHz")
        samples = struct.unpack("<48000h", wav.readframes(48000))
    # Compare identical stretches away from the five millisecond fades.
    first = sum(x*x for x in samples[240:23760])
    second = sum(x*x for x in samples[24240:47760])
    periods = sum(a <= 0 < b for a, b in zip(samples, samples[1:]))
    require(samples[0] == samples[-1] == 0 and periods == 440 and first > 0
            and math.isclose(math.sqrt(second / first), 0.5, abs_tol=0.0001),
            "Check the oscillator, edge fades and half-gain edit")


def run(examples, directory):
    with tempfile.TemporaryDirectory() as tmp:
        output = Path(tmp) / "gain.wav"
        for name, expected in examples.items():
            binary = directory.resolve() / (name + (".exe" if os.name == "nt" else ""))
            argv = [binary, output] if name == "schedule" else [binary]
            result = subprocess.run(argv, cwd=tmp, stdout=subprocess.PIPE, text=True,
                                    encoding="utf-8", check=True, timeout=30)
            require(result.stdout == expected, f"{name}: unexpected output {result.stdout!r}")
        check_wave(output)
    print(f"Matched {len(examples)} transcripts and verified gain.wav.")


def render(directory):
    # Never let mdBook clean the user's destination. Only publish to a new path.
    require(not directory.exists(), f"Choose a new output directory: {directory}")
    with tempfile.TemporaryDirectory() as tmp:
        work = Path(tmp)
        shutil.copy(BOOK / "book.toml", work)
        staged = work / "src"
        code = staged / "code"
        code.mkdir(parents=True)
        appendix = ["", "# Source code", ""]
        for file in sorted((ROOT / "tutorial").iterdir()):
            if file.suffix in (".cpp", ".h"):
                body = re.sub(r"^ *// ANCHOR(?:_END)?: .*\n", "", read(file), flags=re.M)
                (code / (file.name + ".md")).write_text(
                    f"# {file.name}\n\n```cpp\n{body}```\n", encoding="utf-8")
                appendix.append(f"- [{file.name}](code/{file.name}.md)")

        for page in SRC.rglob("*.md"):
            out = staged / page.relative_to(SRC)
            out.parent.mkdir(parents=True, exist_ok=True)

            def relink(match):
                before, link, after = match.groups()
                target = destination(page, link)
                if target == SRC / "SUMMARY.md":
                    target = SRC / "about.md"
                if target.parent == ROOT / "tutorial":
                    target = SRC / "code" / (target.name + ".md")
                if target.is_relative_to(SRC):
                    address = Path(os.path.relpath(target, page.parent)).as_posix()
                else:
                    address = f"{URL}/{target.relative_to(ROOT).as_posix()}"
                return before + address + link[len(link.partition("#")[0]):] + after

            text = LINK.sub(relink, read(page))
            if page.name == "SUMMARY.md":
                text += "\n".join(appendix) + "\n"
            out.write_text(text, encoding="utf-8")
        subprocess.run(["mdbook", "build", work], check=True)
        shutil.copytree(work / "book", directory)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--refresh", action="store_true", help="rewrite marked C++ excerpts")
    parser.add_argument("--bin-dir", type=Path, help="run the chapter executables")
    parser.add_argument("--html", type=Path, help="build with mdBook in a new directory")
    args = parser.parse_args()
    transcripts = check_pages(args.refresh)
    if args.bin_dir:
        run(transcripts, args.bin_dir)
    if args.html:
        render(args.html)
