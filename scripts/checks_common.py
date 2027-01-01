# Copyright 2026 Timothy Place
"""What the check scripts share: the files they read, how a source's text is read, and the
clang-query runner.

The checks of PLAN.md section 7.3 that a compiler cannot make (D30's prefixes, D40's guards,
raw signed shifts, the suppression count, the requirements trace, the length budgets) are scripts in
the tidy job. Each takes --root, the tree it checks (the repository by default), so its
self-test (scripts/tests/) can point it at a fixture tree.

A check that reads a source's text reads it as a compiler's first phases leave it, and not line by
line as it is written: its continued lines joined, a comment a space, a directive found wherever
its "#" is the first thing on a line, and an include's path taken by its segments. `includes` and
`code` are that reading for a check that asks only what a file includes and what its code names;
`Source` is the same reading with the line of the file each thing stands on, for a check that
reports one. A directive's "#" is the mark or the digraph for it, "%:". A character literal opens at
a quote that stands in no number, so a digit separator opens none and `sizeof'"'` opens one.
"""
import bisect
import concurrent.futures
import functools
import json
import os
import pathlib
import re
import shutil
import subprocess
import sys
import tomllib
import typing

REPO = pathlib.Path(__file__).resolve().parent.parent

# A tree's names, which the checks are written in: catenae's are its own file at the root, and a
# second tree's are its file (docs/design/breakout.md, E16).
WORKSHOP = "workshop.toml"

# Never checked: the sketch is throwaway evidence for PLAN.md, the fixtures are deliberately
# wrong, and build trees are not source.
EXCLUDED = ("docs/sketches/", "scripts/tests/fixtures/", "build", ".git/", "_deps/")

# The directories catenae's own C and C++ code lives in.
CODE_DIRS = ("include", "src", "tests", "examples", "bench", "tools", "platform", "tutorial")
LIBRARY_DIRS = ("include", "src")


class Tree:
    """What a tree's workshop.toml says. A tree with no such file is read by catenae's, so the
    battery's small trees are catenae's by default. A name is asked for where a check reads it,
    so a tree's file holds the names of the checks it runs."""

    def __init__(self, root: pathlib.Path, checkouts: dict[str, pathlib.Path] | None = None):
        self.root = root
        own = root / WORKSHOP
        self.path = own if own.is_file() else REPO / WORKSHOP
        with self.path.open("rb") as f:
            self.data = tomllib.load(f)
        self.guide: str = self.data.get("public_surface", {}).get("guide", "")
        # Each other prefix a test may cite, with the checkout whose requirements declare it:
        # the file's, relative to its tree, unless the caller names another.
        self.cited: dict[str, pathlib.Path] = {}
        for entry in self.data.get("requirements", {}).get("cited", []):
            self.cited[entry["prefix"]] = (self.path.parent / entry["checkout"]).resolve()
        for prefix, where in (checkouts or {}).items():
            self.cited[prefix] = where.resolve()

    def named(self, section: str, key: str):
        """A name the running check cannot do without."""
        try:
            return self.data[section][key]
        except KeyError:
            raise SystemExit(f"{self.path}: no {key} under [{section}], which this check reads") from None

    @property
    def guard_prefix(self) -> str:
        return self.named("headers", "guard_prefix")

    @property
    def include_dir(self) -> str:
        return self.named("headers", "include_dir").rstrip("/")

    @property
    def umbrella(self) -> str:
        return self.named("headers", "umbrella")

    @property
    def namespace_prefix(self) -> str:
        return self.named("headers", "namespace_prefix")

    @property
    def public_dirs(self) -> tuple[str, ...]:
        return tuple(self.named("public_surface", "dirs"))

    @property
    def requirement_prefix(self) -> str:
        return self.named("requirements", "prefix")

    @property
    def include_path(self) -> str:
        """The path a header of the include directory is included by: catenae for include/catenae."""
        return self.include_dir.split("/", 1)[1] if self.include_dir.startswith("include/") else self.include_dir


def excluded(rel: str) -> bool:
    return any(rel.startswith(prefix) for prefix in EXCLUDED)


def source_files(root: pathlib.Path, dirs=CODE_DIRS, suffixes=(".h", ".c", ".cpp")) -> list[pathlib.Path]:
    """Every file under the given top-level directories with one of the suffixes, sorted."""
    found = []
    for top in dirs:
        base = root / top
        if not base.is_dir():
            continue
        for path in base.rglob("*"):
            rel = path.relative_to(root).as_posix()
            if path.is_file() and path.suffix in suffixes and not excluded(rel):
                found.append(path)
    return sorted(found)


# A continued line's break, and what may stand before a directive's "#" and between its tokens.
SPLICE = re.compile(r"\\\r?\n")
GAP = r"(?:[ \t\f\v]|/\*(?:[^*]|\*(?!/))*\*/)*"
MARK = r"(?:#|%:)"
INCLUDE = re.compile(rf'^{GAP}{MARK}{GAP}include{GAP}["<]([^">\n]+)[">]', re.MULTILINE)
# What is not code: a comment, and each literal a comment's opening or a macro's name may stand in (a
# raw string, a string, a character), then a directive's line. A raw string opens where its R, with
# its prefix, is no identifier's last letter. A number is taken whole and kept, from its first digit
# through the digits, letters, points and digit separators a compiler reads on as one, so a quote in
# it opens no character literal, and a quote behind a name that ends in a digit or a letter a to f
# (`sizeof'"'`, `u8'a'`) does.
COMMENT = r"//[^\n]*|/\*.*?\*/"
RAW_HEAD = r'(?<![A-Za-z0-9_])(?:u8|[uUL])?R"'
RAW_DELIMITER = r"[^()\\\s]{0,16}"
NUMBER = r"(?<![A-Za-z0-9_])[0-9](?:'[0-9A-Za-z_]|[0-9A-Za-z_.])*"
LITERAL = (rf'{RAW_HEAD}(?P<delimiter>{RAW_DELIMITER})\(.*?\)(?P=delimiter)"'
           r'|"(?:\\.|[^"\\\n])*"'
           r"|'(?:\\.|[^'\\\n])*'"
           rf"|(?P<number>{NUMBER})")
NOT_CODE = re.compile(f"{COMMENT}|{LITERAL}", re.DOTALL)
DIRECTIVE = re.compile(rf"^[ \t\f\v]*{MARK}[^\n]*", re.MULTILINE)
# The directives that include a file. `Source` reads all three; `includes` reads the first.
INCLUDING = ("include", "include_next", "import")
# What `Source` takes whole, each before a comment's opening is looked for in it: the beginning of a
# directive (its "#", or the digraph for it), with the header it includes where that is written out, since
# "//" in a header's name opens no comment; then a comment; then a literal.
_BLANK = r"[ \t\f\v]"
_INCLUDES = "|".join(INCLUDING)
_TOKEN = re.compile(rf'(?P<directive>^{GAP}{MARK}(?:{GAP}(?:{_INCLUDES}){GAP}(?P<header>["<][^">\n]+[">]))?)'
                    rf"|(?P<comment>{COMMENT})|{LITERAL}", re.DOTALL | re.MULTILINE)
_BLOCK_COMMENT = re.compile(r"/\*.*?\*/", re.DOTALL)
_NAMED = re.compile(rf"{_BLANK}*#{_BLANK}*([A-Za-z_]\w*)?")
_HEADER = re.compile(rf'{_BLANK}*#{_BLANK}*(?:{_INCLUDES}){_BLANK}*(["<])([^">\n]+)([">])')
_DIGRAPH = re.compile(rf"^({_BLANK}*)%:")


def blanked(match: re.Match) -> str:
    """What stands for a match of NOT_CODE in a file's code: a number itself, a comment or a literal a space."""
    return match.group(0) if match.group("number") is not None else " "


def normal(path: str) -> str:
    """A path by its segments alone, as a file is found by it: a backslash a slash, no empty or "."
    segment, and each ".." taken with the segment before it. One that climbs out of where it starts
    keeps its leading "..", and one from the file system's root is read from the tree's."""
    parts: list[str] = []
    for part in path.replace("\\", "/").split("/"):
        if part == ".." and parts and parts[-1] != "..":
            parts.pop()
        elif part not in ("", "."):
            parts.append(part)
    return "/".join(parts)


def beside(rel: str, include: str) -> str:
    """The normal path of the file an include names beside the file `rel` that writes it."""
    return normal(f"{pathlib.PurePosixPath(rel).parent.as_posix()}/{include}")


class Traced:
    """A text made from a file's by replacements, which knows where in the file each place of it stood."""

    def __init__(self, text: str, source: "Traced | None" = None, places=(0,), ahead=(0,)):
        self.text, self._source, self._places, self._ahead = text, source, places, ahead

    def sub(self, pattern: re.Pattern, repl) -> "Traced":
        """This text with each match of `pattern` replaced by `repl`, a string or what it gives for the
        match: `pattern.sub(repl, text)`, traced."""
        out, places, ahead, at, length = [], [0], [0], 0, 0
        for match in pattern.finditer(self.text):
            new = repl(match) if callable(repl) else repl
            out += [self.text[at:match.start()], new]
            length += match.start() - at + len(new)
            places.append(length)
            ahead.append(match.end() - length)
            at = match.end()
        out.append(self.text[at:])
        return Traced("".join(out), self, places, ahead)

    def back(self, place: int) -> int:
        """Where the character at `place` stood in the text this one was made from. One of a replacement
        stands that far into what it replaced, so its first character stands where that began."""
        return place + self._ahead[bisect.bisect_right(self._places, place) - 1]

    def origin(self, place: int) -> int:
        """Where the character at `place` stood in the file's text."""
        return place if self._source is None else self._source.origin(self.back(place))

    def file(self) -> str:
        """The file's text."""
        return self.text if self._source is None else self._source.file()

    def line(self, place: int) -> int:
        """The line of the file, from 1, that the character at `place` stood on."""
        return self.file().count("\n", 0, self.origin(place)) + 1


class Directive(typing.NamedTuple):
    """A preprocessor directive as `Source` reads it."""

    line: int          # the line of the file it begins on, which is where a comment before its "#" begins
    name: str          # "include", "define" and the like; empty where no name follows the "#"
    text: str          # the whole of it on one line, each comment a space and a digraph's "#" written "#"
    path: str | None   # of one that includes (INCLUDING) a header written out: the path as it is written
    quoted: bool       # that path stands between quotes, not angle brackets
    after: str         # what follows that header on the directive's line, a comment a space
    digraph: bool      # its "#" is written "%:"; not said of a line of a raw string
    in_literal: bool   # it is a line of a raw string, which a compiler takes for no directive


class Source:
    """A source's text as a check reads it. `joined` is the text with its continued lines joined;
    `uncommented` that with each comment a space, its literals and its directives kept; `code` that
    without its literals and its directives, where a macro written in it is expanded. Each is `Traced`,
    so what is found in one is reported by its line of the file."""

    def __init__(self, text: str):
        self.joined = Traced(text).sub(SPLICE, "")
        self._began: set[int] = set()   # where each directive begins in `joined`
        self._digraphs: set[int] = set()   # and each of those whose "#" is the digraph

    @functools.cached_property
    def uncommented(self) -> Traced:
        return self.joined.sub(_TOKEN, self._kept)

    @functools.cached_property
    def code(self) -> Traced:
        return self.joined.sub(NOT_CODE, blanked).sub(DIRECTIVE, "")

    def _kept(self, match: re.Match) -> str:
        if match.group("comment") is not None:
            return " "
        if match.group("directive") is None:
            return match.group(0)
        self._began.add(match.start())
        header = match.group("header") or ""
        opening = _BLOCK_COMMENT.sub(" ", match.group(0)[:len(match.group(0)) - len(header)])
        if "%:" in opening:
            self._digraphs.add(match.start())
        return opening + header

    def directives(self) -> list[Directive]:
        """Each directive, in the file's order: every line whose first mark is a "#", a line of a raw
        string among them, which `in_literal` tells apart."""
        found, read = [], self.uncommented
        for match in DIRECTIVE.finditer(read.text):
            began = read.back(match.start())
            text, in_literal = _DIGRAPH.sub(r"\1#", match.group(0), 1), began not in self._began
            header = _HEADER.match(text)
            found.append(Directive(read.line(match.start()), _NAMED.match(text).group(1) or "", text,
                                   header.group(2) if header else None,
                                   bool(header) and header.group(1) == header.group(3) == '"',
                                   text[header.end():] if header else "",
                                   began in self._digraphs, in_literal))
        return found


def includes(text: str) -> list[str]:
    """The path of each include of a file, as it is written, its continued lines joined."""
    return INCLUDE.findall(SPLICE.sub("", text))


def code(text: str) -> str:
    """A file's text where a macro written in it is expanded: its continued lines joined, then without
    its comments and literals, then without its preprocessor directives."""
    return DIRECTIVE.sub("", NOT_CODE.sub(blanked, SPLICE.sub("", text)))


def compile_db(build: pathlib.Path) -> list[str]:
    """The files of a compile database, each once, in database order."""
    db = build / "compile_commands.json"
    if not db.is_file():
        raise SystemExit(f"{db}: no compile database (configure with -DCMAKE_EXPORT_COMPILE_COMMANDS=ON)")
    files = [entry["file"] for entry in json.loads(db.read_text())]
    return [f for f in dict.fromkeys(files) if "_deps" not in f]


def path_regex(root: pathlib.Path, dirs) -> str:
    """An llvm::Regex matching files under root's given top-level directories. Specials are
    bracketed, since clang-query's string literals have no escapes."""
    special = set(".^$*+?(){}|[")
    text = "".join(f"[{c}]" if c in special else c for c in root.resolve().as_posix())
    return f"^{text}/({'|'.join(dirs)})/"


def find_clang_query() -> str:
    for name in (os.environ.get("CLANG_QUERY", ""), "clang-query-18", "clang-query"):
        if name and shutil.which(name):
            return name
    raise SystemExit("no clang-query found (clang-tools-18), or set CLANG_QUERY")


NOTE = re.compile(r'^(?P<file>.+?):(?P<line>\d+):(?P<col>\d+): note: "(?P<bind>\w+)" binds here$')


# Files a clang-query run parses at once, and runs at once: clang-query holds every AST of its
# batch, and one of the converters' reference batteries is 854 MB, so JOBS runs of BATCH files
# hold about what one run of 8 did, each run a front end on one core of CI's four.
BATCH = 2
JOBS = int(os.environ.get("CHECKS_JOBS", "0")) or os.cpu_count() or 1


def clang_query(build: pathlib.Path, files: list[str], matchers: list[str]) -> list[tuple[str, int, str, str]]:
    """Runs each matcher over each file; returns (file, line, binding, source line) for every
    binding other than "root", each location once."""
    if not files:
        return []
    args = [find_clang_query(), "-p", str(build)]
    for matcher in matchers:
        args += ["-c", "set output diag", "-c", f"match {matcher}"]
    found = {}
    batches = [files[start:start + BATCH] for start in range(0, len(files), BATCH)]

    def run(batch: list[str]) -> subprocess.CompletedProcess:
        return subprocess.run(args + batch, capture_output=True, text=True)

    # Batches in threads, each waiting on its own clang-query; map gives their results in batch
    # order, and what they find is sorted below, so the report is the same at any JOBS.
    with concurrent.futures.ThreadPoolExecutor(max_workers=JOBS) as pool:
        procs = list(pool.map(run, batches))
    for proc in procs:
        if proc.returncode != 0 and "binds here" not in proc.stdout:
            sys.stderr.write(proc.stdout + proc.stderr)
            raise SystemExit("clang-query failed (see above)")
        for line in proc.stdout.splitlines():
            m = NOTE.match(line)
            if m and m.group("bind") != "root":
                key = (m.group("file"), int(m.group("line")), m.group("bind"))
                found.setdefault(key, "")
    results = []
    for (file, line, bind) in sorted(found):
        text = ""
        try:
            text = pathlib.Path(file).read_text(errors="replace").splitlines()[line - 1].strip()
        except (OSError, IndexError):
            pass
        results.append((file, line, bind, text))
    return results


def report(failures: list[str], ok: str) -> int:
    for failure in failures:
        print(failure)
    if failures:
        print(f"{len(failures)} finding(s).")
        return 1
    print(ok)
    return 0
