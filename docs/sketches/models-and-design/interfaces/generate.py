#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""What the model's compile check would generate, for the parts it is given (throwaway).

    python3 generate.py EXPORT LIBRARY_REFERENCES Part... > interfaces.h
    python3 generate.py --facts EXPORT LIBRARY_REFERENCES Part...

EXPORT is OpenSysML's `-convert api-json` of the model and LIBRARY_REFERENCES the side table
`-library-references` writes beside it (the standard library's types by their stable ids). Each
part named, as its qualified name, becomes a partial specialization of `catenae_model::conforms`
over the class template its name gives, its template parameters the attributes it declares in
their order, and a static_assert for each operation of its contract and facets: the call its
action def's parameters spell compiles, returns what the one result that is not frames says, and
is noexcept. The attributes it inherits from its contract are static members of the stated type.

--facts prints what the export carries for each part named (its template parameters, each
operation with its action def and the parameters' directions and types, each call it performs)
and each message of an interaction, with the action def it carries. Read through
scripts/check_model.py's reader, so what it uses is what the export carries. It is the
amendment's evidence, not the check: nothing builds on it.
"""
import json
import pathlib
import re
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[4] / "scripts"))
from check_model import Model, ident  # noqa: E402

# Each item that crosses an interface, spelled in C++ for the type checked, `{P}`. Frames are the
# port of the parameter's name; a Value is the part's first template parameter; a Spec has no
# spelling, each designer taking its own, so an operation with one is checked by name alone.
ITEMS = {
    "CatenaeContracts::State": "typename {P}::state",
    "CatenaeContracts::Workspace": "typename {P}::workspace",
    "CatenaeContracts::Design": "typename {P}::design_type",
    "CatenaeContracts::Report": "typename {P}::report_type",
    "CatenaeContracts::StageLatency": "catenae::stage_latency",
    "CatenaeContracts::JunctionLatency": "catenae::junction_latency",
    "CatenaeContracts::Made": "catenae::expected<{P}, catenae::status>",
    "ScalarValues::Natural": "std::size_t",
    "ScalarValues::Boolean": "bool",
    "ScalarValues::Integer": "int",
}
FRAMES = "CatenaeContracts::Frames"
VALUE = "CatenaeContracts::Value"
SPEC = "CatenaeContracts::Spec"
FORMAT = "CatenaeContracts::Format"


def snake(name: str) -> str:
    return re.sub(r"(?<!^)(?=[A-Z])", "_", name).lower()


class Generator:
    def __init__(self, export: list[dict], library: list[dict]):
        self.m = Model(export)
        self.library = {e["@id"]: e["qualifiedName"] for e in library}
        self.by_q = {self.m.q(i): i for i in self.m.qname}

    def type_name(self, i: str) -> str | None:
        t = self.m.typing(i)
        if t is None:
            return None
        return self.library.get(t) or self.m.q(t)

    def redefined(self, i: str) -> str | None:
        for rel in self.m.relationships(i):
            if rel.get("@type") == "Redefinition":
                return ident(rel.get("redefinedFeature"))
        return None

    def action_def(self, i: str) -> str | None:
        """An action usage's definition: its own typing, or that of the feature it redefines."""
        seen = set()
        while i and i not in seen:
            seen.add(i)
            t = self.m.typing(i)
            if t:
                return t
            i = self.redefined(i)
        return None

    def lineage(self, i: str) -> list[str]:
        """The part and every definition it specializes, the part first."""
        order, todo = [], [i]
        while todo:
            x = todo.pop(0)
            if x in order or x not in self.m.by_id:
                continue
            order.append(x)
            todo += self.m.generals(x)
        return order

    def owned(self, i: str, kind: str) -> list[dict]:
        return [c for _, c in self.m.children(i) if c.get("@type") == kind]

    def parameters(self, definition: str) -> list[tuple[str, str, str]]:
        return [(self.m.name(c) or "?", c.get("direction") or "in", self.type_name(c["@id"]) or "?")
                for c in self.owned(definition, "ReferenceUsage") if c.get("direction")]

    def generate(self, part_q: str) -> tuple[str, list[str], list[str]]:
        m = self.m
        part = self.by_q[part_q]
        by_name = []
        meta = m.metadata(part)
        header = (meta.get("Public", {}).get("header") or ["?"])[0].removeprefix("include/")
        cls = "catenae::" + snake(m.name(m.by_id[part]))

        params = []
        for a in self.owned(part, "AttributeUsage"):
            t = self.type_name(a["@id"])
            if t is None or t == FORMAT:
                kind = "typename"
            elif t == "ScalarValues::Natural":
                kind = "std::size_t"
            elif m.by_id.get(m.typing(a["@id"]), {}).get("@type") == "EnumerationDefinition":
                kind = "catenae::" + snake(t.split("::")[-1])
            else:
                kind = "typename"
            params.append((kind, m.name(a)))
        first = params[0][1] if params else None

        # The actions and inherited attributes, the most specific declaration of each name first.
        lineage = self.lineage(part)
        actions: dict[str, tuple[str, str]] = {}
        members: dict[str, tuple[str, str]] = {}
        for x in lineage:
            for a in self.owned(x, "ActionUsage"):
                name = m.name(a) or m.name(m.by_id.get(self.redefined(a["@id"]) or "", {}))
                d = self.action_def(a["@id"])
                if name and d and name not in actions:
                    actions[name] = (d, m.q(x))
            if x != part:
                for a in self.owned(x, "AttributeUsage"):
                    if m.name(a) not in members:
                        members[m.name(a)] = (self.type_name(a["@id"]) or "?", m.q(x))

        def spell(item: str, P: str) -> str | None:
            s = ITEMS.get(item)
            return s.format(P=P) if s else None

        out = []
        out.append(f"// {part_q} :> {', '.join(m.q(g) for g in m.generals(part))}")
        out.append(f"template <{', '.join(f'{k} {n}' for k, n in params)}>")
        out.append(f"struct conforms<{cls}<{', '.join(n for _, n in params)}>> {{")
        out.append(f"    using Part = {cls}<{', '.join(n for _, n in params)}>;")
        for name, (t, owner) in members.items():
            R = spell(t, "Part")
            if R is None:
                by_name.append(f"{part_q}::{name} ({t})")
                continue
            out.append("")
            out.append(f"    // {name} : {t}, from {owner}")
            out.append(f"    template <typename P> using {name}_member = decltype(P::{name});")
            out.append(f'    static_assert(is_detected<{name}_member, Part>, "{part_q}: no static member {name}");')
            out.append(f'    static_assert(returns<{name}_member, Part, {R}>, "{part_q}: {name} is not {R}");')
        for name, (d, owner) in actions.items():
            dq = m.q(d)
            mutating = "Mutating" in m.metadata(d)
            args, results, unspelled = [], [], []
            for pname, direction, t in self.parameters(d):
                if t == FRAMES:
                    view = "input_view" if direction == "in" else "output_view"
                    args.append(f"typename P::{pname}_port::{view}")
                elif t == VALUE:
                    args.append(f"const {first}&" if direction == "in" else f"apply_value<const {first}&>")
                elif t == SPEC:
                    unspelled.append(pname)
                elif direction == "out":
                    results.append(t)
                else:
                    s = spell(t, "P")
                    if s is None:
                        unspelled.append(pname)
                    elif direction == "inout":
                        args.append(f"{s}&")
                    elif t.startswith("ScalarValues::"):
                        args.append(s)
                    else:
                        args.append(f"const {s}&")
            if len(results) > 1:
                raise SystemExit(f"{dq}: more than one result ({results})")
            if unspelled:
                by_name.append(f"{part_q}::{name} ({dq}: {', '.join(unspelled)} has no C++ spelling)")
                out.append("")
                out.append(f"    // {name} : {dq}, from {owner}: by name only, {', '.join(unspelled)} has no C++ spelling")
                continue
            R = spell(results[0], "Part") if results else "void"
            obj = "std::declval<P&>()" if mutating else "std::declval<const P&>()"
            call = f"{obj}.{name}({', '.join(f'std::declval<{a}>()' for a in args)})"
            shown = f"{name}({', '.join(a.replace('typename P::', '') for a in args)})"
            out.append("")
            out.append(f"    // {name} : {dq}, from {owner}")
            out.append(f"    template <typename P> using {name}_call = decltype({call});")
            out.append(f"    template <typename P> using {name}_nothrow = std::bool_constant<noexcept({call})>;")
            out.append(f'    static_assert(is_detected<{name}_call, Part>, "{part_q}: {shown}{"" if mutating else " const"} does not compile ({dq})");')
            out.append(f'    static_assert(returns<{name}_call, Part, {R}>, "{part_q}: {name} does not return {R} ({dq})");')
            out.append(f'    static_assert(nothrow<{name}_nothrow, Part>, "{part_q}: {name} is not noexcept ({dq})");')
        out.append("")
        out.append("    static constexpr bool value = true;")
        out.append("};")
        return header, out, by_name


PREAMBLE = """\
// What the model's compile check would generate (docs/sketches/models-and-design/interfaces/).
// Copyright 2026 Timothy Place

#ifndef CATENAE_MODEL_INTERFACES_H
#define CATENAE_MODEL_INTERFACES_H

{includes}
#include <cstddef>
#include <type_traits>
#include <utility>

namespace catenae_model {{

struct nonesuch {{}};
template <typename, template <typename> class Op, typename P>
struct detector {{
    using type                  = nonesuch;
    static constexpr bool value = false;
}};
template <template <typename> class Op, typename P>
struct detector<std::void_t<Op<P>>, Op, P> {{
    using type                  = Op<P>;
    static constexpr bool value = true;
}};
template <template <typename> class Op, typename P>
constexpr bool is_detected = detector<void, Op, P>::value;
template <template <typename> class Op, typename P, typename R>
constexpr bool returns = !is_detected<Op, P> ||
    std::is_same_v<std::remove_cv_t<std::remove_reference_t<typename detector<void, Op, P>::type>>, R>;
template <template <typename> class Op, typename P>
constexpr bool nothrow = std::conditional_t<is_detected<Op, P>, typename detector<void, Op, P>::type, std::true_type>::value;

/// What a taken value is applied to.
template <typename A>
struct apply_value {{
    void operator()(A) const noexcept {{}}
}};

/// A type the model has no part for has no specialization, and naming it does not compile.
template <typename T>
struct conforms;
"""


def facts(g: Generator, parts: list[str]) -> None:
    m = g.m
    for p in parts:
        i = g.by_q[p]
        params = [f"{m.name(a)} : {(g.type_name(a['@id']) or 'any').split('::')[-1]}"
                  for a in g.owned(i, "AttributeUsage")]
        print(f"{p}<{', '.join(params)}> :> {', '.join(m.q(x).split('::')[-1] for x in m.generals(i))}")
        shown = set()
        for x in g.lineage(i):
            for a in g.owned(x, "ActionUsage"):
                name = m.name(a) or m.name(m.by_id.get(g.redefined(a["@id"]) or "", {}))
                if name in shown:
                    continue
                shown.add(name)
                d = g.action_def(a["@id"])
                sig = ", ".join(f"{dr} {n} : {t.split('::')[-1]}" for n, dr, t in g.parameters(d))
                calls = []
                for _, c in m.children(a["@id"]):
                    if c.get("@type") == "PerformActionUsage":
                        chain = [ident(y) for y in (m.by_id.get(m.referenced(c["@id"]), {}).get("chainingFeature") or [])]
                        calls.append(".".join(m.name(m.by_id.get(y, {})) or "?" for y in chain))
                where = "" if x == i else f" (from {m.q(x).split('::')[-1]})"
                if x == i and g.redefined(a["@id"]):
                    where = f" (redefines {m.q(g.redefined(a['@id'])).split('::')[-2]}'s)"
                print(f"  {name} : {m.q(d).split('::')[-1]}({sig}){where}"
                      + (f" performs {', '.join(calls)}" if calls else ""))
    for occ in m.of("OccurrenceDefinition"):
        for _, c in m.children(occ["@id"]):
            if c.get("@type") not in ("FlowUsage", "SuccessionFlowUsage", "Message"):
                continue
            payload = [m.q(g.m.typing(x["@id"])) for _, x in m.children(c["@id"])
                       if x.get("@type") == "PayloadFeature"]
            print(f"message {m.q(occ['@id']).split('::')[-1]}::{m.name(c)} carries {', '.join(payload) or '?'}")


def main() -> int:
    show = sys.argv[1] == "--facts"
    export, library, *parts = sys.argv[2:] if show else sys.argv[1:]
    g = Generator(json.loads(pathlib.Path(export).read_text()), json.loads(pathlib.Path(library).read_text()))
    if show:
        facts(g, parts)
        return 0
    headers, bodies, by_name = [], [], []
    for p in parts:
        header, body, names = g.generate(p)
        headers.append(f"#include <{header}>")
        bodies += [""] + body
        by_name += names
    print(PREAMBLE.format(includes="\n".join(sorted(set(headers)))))
    print("\n".join(bodies))
    print("\n} // namespace catenae_model\n\n#endif")
    for n in by_name:
        print(f"by name: {n}", file=sys.stderr)
    return 0


if __name__ == "__main__":
    sys.exit(main())
