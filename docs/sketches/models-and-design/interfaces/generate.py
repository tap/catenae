#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""The model's compile check, generated for the parts it is given (throwaway).

    python3 generate.py EXPORT LIBRARY_REFERENCES [--format CLANG_FORMAT] Part... > interfaces.h
    python3 generate.py --trait-members EXPORT LIBRARY_REFERENCES Part... > interfaces.h
    python3 generate.py --facts EXPORT LIBRARY_REFERENCES Part...

EXPORT is OpenSysML's `-convert api-json` of the model and LIBRARY_REFERENCES the side table
`-library-references` writes beside it. Each part named, as its qualified name, becomes a partial
specialization of `catenae_model::conforms` over its class template, which a forward declaration
names and no header is included for. What it asserts is what the traits do not (section 5.7 of the
plan, choices B, D and E of the audit):

- the template's parameters, each of the kind its attribute's type is, a bound one (a refinement's
  `:>>` with a value) written as its value, so each refinement has a specialization of its own;
- the contract's trait, instantiated (`sizeof(catenae::stage_traits<P>)`), for a part whose
  contract names one, and none of the members that trait requires again;
- each of its ports' format and channels where the part binds them, and each attribute it binds;
- each attribute and item that is its own or a facet's, by its type;
- each operation that is its own or a facet's: the exact pointer to member (or to function, for
  `@Static`) its parameters spell, by an implicit conversion, which takes a base's member and picks
  one of an overload set by its type, and `noexcept` where `@Nothrow` says so; for `@CallForm`,
  the call, its result and `noexcept`, and that the call does not compile on a constant part
  (`@Mutating`) or with a constant argument where the parameter is `inout` or `out`;
- for `@Holds`, the check of each part it holds.

A part `@Unchecked` is listed with its reason, an abstract one is left to its refinements, a
part with no class template names none, and a value type, a part with no operation, is listed as
checked for its template parameters alone (the maintainer's answer to O27). An operation's
parameters are its definition's, each replaced by a usage's redefinition of the same name; a usage
that adds a parameter is refused, as is a template parameter of a kind with no one C++ type.

--trait-members asserts the members a trait requires by their exact type too: the alternative to
choice B that O24 asked about and its answer declined, measured by measure.sh's section 2 and not
the check.

--facts prints what the export carries for each part named: the amendment's evidence, read
through scripts/check_model.py's reader.
"""
import json
import pathlib
import re
import shutil
import subprocess
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[4] / "scripts"))
from check_model import Model, ident  # noqa: E402

CONTRACTS = "CatenaeContracts"
FRAMES = f"{CONTRACTS}::Frames"
VALUE = f"{CONTRACTS}::Value"
FORMAT = f"{CONTRACTS}::Format"
TYPE = f"{CONTRACTS}::Type"
PARAMETER_KINDS = ("ReferenceUsage", "AttributeUsage", "ItemUsage")


class Refused(Exception):
    pass


def snake(name: str) -> str:
    return re.sub(r"(?<!^)(?=[A-Z])", "_", name).lower()


class Generator:
    def __init__(self, export: list[dict], library: list[dict], trait_members: bool = False):
        self.m = Model(export)
        self.trait_members = trait_members
        self.library = {e["@id"]: e["qualifiedName"] for e in library}
        self.by_q = {self.m.q(i): i for i in self.m.qname}
        self.declarations: dict[str, list[str]] = {}  # namespace -> declarations, in order

    # --- The reader's facts ----------------------------------------------------------------

    def meta(self, i: str | None) -> dict:
        return self.m.metadata(i) if i else {}

    def first(self, i: str | None, definition: str, attribute: str) -> str | None:
        values = self.meta(i).get(definition, {}).get(attribute) or []
        return values[0] if values else None

    def type_q(self, i: str) -> str | None:
        t = self.m.typing(i)
        return None if t is None else (self.library.get(t) or self.m.q(t))

    def redefined(self, i: str) -> str | None:
        for rel in self.m.relationships(i):
            if rel.get("@type") == "Redefinition":
                return ident(rel.get("redefinedFeature"))
        return None

    def name_of(self, i: str | None) -> str | None:
        """A feature's name: its own, or that of the feature it redefines."""
        seen = set()
        while i and i not in seen:
            seen.add(i)
            n = self.m.name(self.m.by_id.get(i, {}))
            if n:
                return n
            i = self.redefined(i)
        return None

    def defining(self, i: str) -> str | None:
        """A usage's definition: its own typing, or that of the feature it redefines."""
        seen = set()
        while i and i not in seen:
            seen.add(i)
            t = self.m.typing(i)
            if t:
                return t
            i = self.redefined(i)
        return None

    def lineage(self, i: str) -> list[str]:
        """The part and every definition it specializes, the part first, breadth first."""
        order, todo = [], [i]
        while todo:
            x = todo.pop(0)
            if x in order or x not in self.m.by_id:
                continue
            order.append(x)
            todo += self.m.generals(x)
        return order

    def owned(self, i: str, *kinds: str) -> list[dict]:
        return [c for _, c in self.m.children(i) if c.get("@type") in kinds]

    def value_of(self, i: str) -> str | None:
        """What a feature's value refers to, by id."""
        for rel, child in self.m.children(i):
            if rel.get("@type") == "FeatureValue" and child.get("referent"):
                return ident(child["referent"])
        for rel in self.m.relationships(i):
            if rel.get("@type") == "FeatureValue":
                value = self.m.by_id.get(ident(rel.get("value")) or "", {})
                if value.get("referent"):
                    return ident(value["referent"])
        return None

    def has_value(self, i: str) -> bool:
        """Whether a feature has a value of any kind: a reference or a literal."""
        return (any(rel.get("@type") == "FeatureValue" for rel, _ in self.m.children(i))
                or any(rel.get("@type") == "FeatureValue" for rel in self.m.relationships(i)))

    def many(self, i: str) -> bool:
        """Whether a feature's multiplicity has no upper bound: a pack, or one per control."""
        for _, c in self.m.children(i):
            if c.get("@type") == "MultiplicityRange":
                if any(b.get("@type") == "LiteralInfinity" for _, b in self.m.children(c["@id"])):
                    return True
        return False

    def traits_contract(self, i: str) -> bool:
        return "Traits" in self.meta(i)

    # --- Spelling ----------------------------------------------------------------------------

    def spelled(self, d: str) -> str | None:
        """The C++ spelling of a definition: its @Spelled, or a general's."""
        for x in self.lineage(d):
            s = self.first(x, "Spelled", "cpp")
            if s:
                return s
        return None

    def literal(self, i: str) -> str:
        """An enumeration literal as C++."""
        s = self.first(i, "Spelled", "cpp")
        if s:
            return s
        return f"{self.enum_cpp(self.m.parent[i])}::{self.m.name(self.m.by_id[i])}"

    def enum_cpp(self, d: str) -> str:
        return self.first(d, "Spelled", "cpp") or f"catenae::{snake(self.m.name(self.m.by_id[d]) or '?')}"

    def declare(self, cpp: str, text: str) -> None:
        namespace = cpp.rsplit("::", 1)[0] if "::" in cpp else ""
        if text not in self.declarations.setdefault(namespace, []):
            self.declarations[namespace].append(text)

    def kind(self, a: str, where: str) -> tuple[str, bool]:
        """A template parameter's kind, and whether it is a pack."""
        t = self.m.typing(a)
        tq = self.type_q(a)
        d = self.m.by_id.get(t or "", {})
        pack = self.many(a)
        if tq in (FORMAT, TYPE):
            return "typename", pack
        if d.get("@type") == "EnumerationDefinition":
            cpp = self.enum_cpp(t)
            underlying = self.first(t, "Underlying", "type")
            if not underlying:
                raise Refused(f"{where}: the enumeration {tq} states no @Underlying, so it cannot be declared")
            self.declare(cpp, f"enum class {cpp.rsplit('::', 1)[-1]} : {underlying};")
            return cpp, pack
        s = self.spelled(t) if t else None
        if d.get("@type") == "AttributeDefinition" and s:
            return s, pack
        raise Refused(f"{where}: {self.m.name(self.m.by_id[a])} is of {tq or 'no type'}, which has no one C++ kind")

    def item(self, d: str, P: str, params: dict[str, str], where: str) -> str:
        s = self.spelled(d)
        if s is None:
            raise Refused(f"{where}: {self.m.q(d)} has no C++ spelling")
        for x in self.lineage(d):
            if self.first(x, "Spelled", "cpp"):
                declaration = self.first(x, "Spelled", "declaration")
                if declaration:
                    self.declare(s.split("<")[0], declaration)
                break
        out = s.replace("{P}", P)
        for name, value in params.items():
            out = out.replace("{" + name + "}", value)
        if "{" in out:
            raise Refused(f"{where}: {self.m.q(d)} is spelled {s}, which names a parameter the part has not")
        return out

    # --- A part ------------------------------------------------------------------------------

    def template_def(self, part: str) -> str | None:
        for x in self.lineage(part):
            if any("TemplateParameter" in self.meta(a["@id"]) for a in self.owned(x, "AttributeUsage")):
                return x
        return None

    def template_parameters(self, part: str, where: str) -> list[dict]:
        """Each parameter of the class template, in order, with its kind and any value a
        refinement binds it to."""
        tdef = self.template_def(part)
        if tdef is None:
            return []
        out = []
        for a in self.owned(tdef, "AttributeUsage"):
            if "TemplateParameter" in self.meta(a["@id"]):
                if self.has_value(a["@id"]):
                    raise Refused(f"{where}: the template parameter {self.m.name(a)} has a value; a refinement "
                                  f"binds one by redefining it, and a default is the header's")
                kind, pack = self.kind(a["@id"], where)
                out.append({"id": a["@id"], "name": self.m.name(a), "kind": kind, "pack": pack, "bound": None})
        # A refinement between the part and the template binds a parameter by redefining it.
        for x in self.lineage(part):
            if x == tdef:
                break
            for a in self.owned(x, "AttributeUsage"):
                r = self.redefined(a["@id"])
                for p in out:
                    if r == p["id"] and p["bound"] is None:
                        v = self.value_of(a["@id"])
                        if v is None:
                            raise Refused(f"{where}: {p['name']} is redefined without a value")
                        parent = self.m.by_id.get(self.m.parent.get(v, ""), {})
                        if parent.get("@type") == "EnumerationDefinition":
                            # A literal is spelled by its position, which a forward declaration
                            # lets the head name; the body holds the position to the literal.
                            literals = [c["@id"] for c in self.owned(parent["@id"], "EnumerationUsage")]
                            enum = self.enum_cpp(parent["@id"])
                            p["bound"] = f"static_cast<{enum}>({literals.index(v)})"
                            p["literal"] = (enum, self.m.name(self.m.by_id[v]), literals.index(v))
                        else:
                            p["bound"] = self.spell_value(v, out)
        return out

    def spell_value(self, v: str, params: list[dict]) -> str:
        for p in params:
            if p["id"] == v:
                return p["bound"] or p["name"]
        parent = self.m.by_id.get(self.m.parent.get(v, ""), {})
        if parent.get("@type") == "EnumerationDefinition":
            return self.literal(v)
        raise Refused(f"a value of {self.m.q(v)} has no C++ spelling")

    def class_cpp(self, part: str) -> tuple[str, str]:
        """The class template's name and its key."""
        tdef = self.template_def(part) or part
        cpp = self.first(tdef, "Spelled", "cpp") or f"catenae::{snake(self.m.name(self.m.by_id[tdef]) or '?')}"
        return cpp, "struct" if "Struct" in self.meta(tdef) else "class"

    def operations(self, part: str, where: str) -> list[dict]:
        """Each operation the check states, the part's own and its facets' (a contract with a
        trait is the trait's), at its most specific usage, with its definition's parameters as the
        usages redefine them."""
        m = self.m
        usages: dict[str, list[tuple[str, dict]]] = {}
        for x in self.lineage(part):
            for a in self.owned(x, "ActionUsage", "CalculationUsage"):
                name = self.name_of(a["@id"])
                if name:
                    usages.setdefault(name, []).append((x, a))
        ops = []
        self.unchecked: list[tuple[str, str]] = []
        for name, found in usages.items():
            if "Unchecked" in self.meta(found[0][1]["@id"]):
                self.unchecked.append((name, self.first(found[0][1]["@id"], "Unchecked", "reason")))
                continue
            d = self.defining(found[0][1]["@id"])
            if d is None:
                raise Refused(f"{where}: {name} is an action with no definition; an operation is typed by "
                              f"its definition, or is @Unchecked with its reason")
            declared = [owner for owner, u in found if not self.redefined(u["@id"])]
            if not declared or (self.traits_contract(declared[-1]) and not self.trait_members):
                continue
            params = []
            for rel, c in m.children(d):
                if c.get("@type") in PARAMETER_KINDS and c.get("direction"):
                    params.append({"id": c["@id"], "name": m.name(c), "direction": c["direction"],
                                   "type": m.typing(c["@id"]), "many": self.many(c["@id"]),
                                   "result": rel.get("@type") == "ReturnParameterMembership",
                                   "meta": self.meta(c["@id"])})
            chain = [u for _, u in reversed(found)]
            for u in chain:
                for c in self.owned(u["@id"], *PARAMETER_KINDS):
                    if not c.get("direction"):
                        continue
                    r = self.redefined(c["@id"])
                    hit = [p for p in params if r and (p["id"] == r or p["name"] == self.name_of(r))]
                    if not hit:
                        raise Refused(f"{where}: {name} adds the parameter {m.name(c)}, which its definition "
                                      f"{m.q(d)} has not; an operation's parameters are its definition's")
                    hit[0]["type"] = m.typing(c["@id"]) or hit[0]["type"]
                    hit[0]["id"] = c["@id"]
                    hit[0]["meta"] = {**hit[0]["meta"], **self.meta(c["@id"])}
            flags: dict = {}
            for x in [d] + [u["@id"] for u in chain]:
                flags.update(self.meta(x))
            ops.append({"name": name, "def": d, "owner": m.q(declared[-1]), "params": params, "flags": flags})
        return ops

    def signature(self, op: dict, P: str, params: dict[str, str], where: str) -> dict:
        """An operation's arguments (each with its direction and whether it is a reference the
        call writes), its result, and whether it takes one argument for each control."""
        args, controls, result = [], False, "void"
        for p in op["params"]:
            t = p["type"]
            if p["result"]:
                result = self.item(t, P, params, where)
                if "ConstReference" in p["meta"]:
                    result = f"const {result}&"
            elif self.m.q(t) == FRAMES and p["many"]:
                controls = True
            elif self.m.q(t) == FRAMES:
                view = "input_view" if p["direction"] == "in" else "output_view"
                args.append((f"typename {P}::{p['name']}_port::{view}", p["direction"], False))
            else:
                s = self.item(t, P, params, where)
                if p["direction"] in ("inout", "out"):
                    args.append((f"{s}&", p["direction"], True))
                elif self.m.by_id.get(t, {}).get("@type") == "AttributeDefinition":
                    args.append((s, "in", False))
                else:
                    args.append((f"const {s}&", "in", False))
        return {"args": args, "controls": controls, "result": result}

    def generate(self, part_q: str) -> tuple[list[str], list[str]]:
        m = self.m
        part = self.by_q[part_q]
        where = part_q
        if "Unchecked" in self.meta(part):
            return [], [f"{part_q}: unchecked, {self.first(part, 'Unchecked', 'reason')}"]
        if m.by_id[part].get("isAbstract"):
            return [], [f"{part_q}: abstract, its refinements are checked"]
        tparams = self.template_parameters(part, where)
        if not tparams:
            functions = sorted({self.name_of(a["@id"]) for a in self.owned(part, "ActionUsage", "CalculationUsage")} - {None})
            return [], [f"{part_q}: no class template; its functions are unchecked: {', '.join(functions) or 'none'}"]
        cls, key = self.class_cpp(part)
        free = [p for p in tparams if p["bound"] is None]
        names = {p["name"]: (p["bound"] or p["name"]) for p in tparams}

        def parameter(p: dict) -> str:
            return f"{p['kind']}{'...' if p['pack'] else ''} {p['name']}"

        self.declare(cls, f"template <{', '.join(parameter(p) for p in tparams)}>\n{key} {cls.rsplit('::', 1)[-1]};")
        full = f"{cls}<{', '.join((p['bound'] or p['name']) + ('...' if p['pack'] else '') for p in tparams)}>"
        out = [f"/// {part_q} :> {', '.join(m.q(g).split('::')[-1] for g in m.generals(part))}",
               f"template <{', '.join(parameter(p) for p in free)}>", f"struct conforms<{full}> {{"]
        body: list[str] = []
        listed: list[str] = []

        def assertion(cond: str, message: str) -> None:
            body.append(f'static_assert({cond}, "{where}: {message}");')

        def alias(name: str, text: str) -> None:
            body.append(f"template <typename P>\nusing {name} = {text};")

        for p in tparams:
            if p.get("literal"):
                enum, literal, index = p["literal"]
                if not free:
                    raise Refused(f"{where}: {p['name']} is bound to a literal and no parameter is left free")
                assertion(f"dependent<{enum}, {free[0]['name']}{'...' if free[0]['pack'] else ''}>::type::{literal} == "
                          f"static_cast<{enum}>({index})",
                          f"{enum.rsplit('::', 1)[-1]}::{literal} is not its literal {index} in the model")
        own_start = len(body)
        lineage = self.lineage(part)
        trait = next((self.first(x, "Traits", "cpp") for x in lineage if self.traits_contract(x)), None)
        if trait:
            assertion(f"sizeof({trait}<{full}>) > 0", f"{trait} rejects it")
        holds = self.first(part, "Holds", "parameter")
        if holds:
            p = next((t for t in tparams if t["name"] == holds), None)
            if p is None:
                raise Refused(f"{where}: @Holds names {holds}, which is not a template parameter")
            assertion(f"(conforms<{holds}>::value && ...)" if p["pack"] else f"conforms<{holds}>::value",
                      "what it holds does not conform")

        # What the part binds, and the attributes and items that are its own or a facet's.
        contract_members = set()
        for x in lineage:
            if self.traits_contract(x):
                contract_members |= {m.name(c) for c in self.owned(x, "AttributeUsage", "ItemUsage", "PortUsage")}
        seen: set = set()
        template_ids = {t["id"] for t in tparams}
        for x in lineage:
            if self.traits_contract(x):
                continue
            for c in self.owned(x, "PortUsage"):
                pname = self.name_of(c["@id"])
                for b in self.owned(c["@id"], "AttributeUsage"):
                    bname, v = self.name_of(b["@id"]), self.value_of(b["@id"])
                    if v is None and self.has_value(b["@id"]):
                        raise Refused(f"{where}: {pname}'s {bname} is bound to a literal; a binding names a "
                                      f"template parameter or a definition's literal")
                    if v is None or (pname, bname) in seen:
                        continue
                    seen.add((pname, bname))
                    value = self.spell_value(v, tparams)
                    if bname == "format":
                        assertion(f"std::is_same<typename {full}::{pname}_port::format, {value}>::value",
                                  f"{pname}_port's format is not {value}")
                    else:
                        assertion(f"{full}::{pname}_port::{bname} == {value}", f"{pname}_port::{bname} is not {value}")
            for c in self.owned(x, "AttributeUsage"):
                if c["@id"] in template_ids or self.redefined(c["@id"]) in template_ids:
                    continue
                aname = self.name_of(c["@id"])
                if aname in seen:
                    continue
                seen.add(aname)
                t = self.defining(c["@id"])
                if aname not in contract_members and t:
                    s = self.item(t, full, names, where)
                    alias(f"{aname}_member", f"decltype(P::{aname})")
                    assertion(f"std::is_same<detected_t<{aname}_member, {full}>, const {s}>::value",
                              f"{aname} is not a static constant {s}")
                v = self.value_of(c["@id"])
                if v is None and self.has_value(c["@id"]):
                    raise Refused(f"{where}: {aname} is bound to a literal; a binding names a template "
                                  f"parameter or a definition's literal")
                if v is not None:
                    value = self.spell_value(v, tparams)
                    assertion(f"{full}::{aname} == {value}", f"{aname} is not {value}")
            for c in self.owned(x, "ItemUsage"):
                iname = self.name_of(c["@id"])
                if iname in seen or iname in contract_members or self.type_q(c["@id"]) == VALUE:
                    continue
                seen.add(iname)
                alias(f"{iname}_member", f"typename P::{iname}")
                assertion(f"is_detected<{iname}_member, {full}>", f"no member type {iname}")

        ops = self.operations(part, where)
        listed += [f"{part_q}::{n} unchecked: {r}" for n, r in self.unchecked]
        for op in ops:
            name, flags = op["name"], op["flags"]
            sig = self.signature(op, "P", names, where)
            result = self.signature(op, full, names, where)["result"]
            plain = [a for a, _, _ in sig["args"]]
            shown_args = plain + (["controls..."] if sig["controls"] else [])
            static = "Static" in flags
            const = "" if static or "Mutating" in flags else " const"
            shown = (f"{'static ' if static else ''}{sig['result']} {name}("
                     f"{', '.join(a.replace('typename P::', '') for a in shown_args)}){const}").replace("typename P::", "")
            nothrow = "Nothrow" in flags
            # A contract's row that does not say noexcept leaves it to the component; a
            # component's own operation is noexcept exactly where the model says so.
            own = "Row" not in self.meta(op["def"])
            if "CallForm" in flags:
                listed.append(f"{part_q}::{name} by its call: {(flags['CallForm'].get('reason') or ['?'])[0]}")
                obj = "P" if static else ("std::declval<P&>()" if "Mutating" in flags else "std::declval<const P&>()")

                def call(object_: str, arguments: list[str]) -> str:
                    dot = "::" if object_ == "P" else "."
                    return f"{object_}{dot}{name}({', '.join(f'std::declval<{a}>()' for a in arguments)})"

                alias(f"{name}_call", f"decltype({call(obj, plain)})")
                assertion(f"std::is_same<detected_t<{name}_call, {full}>, {result}>::value",
                          f"{shown} does not compile or returns another type")
                alias(f"{name}_nothrow", f"std::enable_if_t<noexcept({call(obj, plain)})>")
                if nothrow:
                    assertion(f"is_detected<{name}_nothrow, {full}>", f"{name} is not noexcept")
                elif own:
                    assertion(f"!is_detected<{name}_nothrow, {full}>", f"{name} is noexcept, which the model does not say")
                if "Mutating" in flags and not static:
                    alias(f"{name}_on_constant", f"decltype({call('std::declval<const P&>()', plain)})")
                    assertion(f"!is_detected<{name}_on_constant, {full}>", f"{name} compiles on a constant part")
                for k, (a, direction, ref) in enumerate(sig["args"]):
                    if ref:
                        constant = plain[:k] + ["const " + a] + plain[k + 1:]
                        alias(f"{name}_constant_{k}", f"decltype({call(obj, constant)})")
                        assertion(f"!is_detected<{name}_constant_{k}, {full}>",
                                  f"{name} compiles with its {direction} argument {k + 1} constant")
                continue
            arguments = ", ".join(plain + (["typename C::input_view..."] if sig["controls"] else []))
            pointer = f"{sig['result']} (*)({arguments})" if static else f"{sig['result']} (P::*)({arguments}){const}"
            alias(f"{name}_address", f"decltype(&P::{name})")
            assertion(f"is_detected<{name}_address, {full}>",
                      f"{name} is not one function of that name: absent, a template or an overload set, "
                      f"which the model writes @CallForm")
            for suffix, tail in [("", ""), ("_nothrow", " noexcept")]:
                if sig["controls"]:
                    body.append(f"template <typename P, typename L = typename P::controls>\nstruct {name}_type{suffix};")
                    body.append(f"template <typename P, typename... C>\nstruct {name}_type{suffix}<P, catenae::control_list<C...>> {{\n"
                                f"    using type = {pointer}{tail};\n}};")
                    alias(f"{name}_member{suffix}", f"decltype(exactly<typename {name}_type{suffix}<P>::type>(&P::{name}))")
                else:
                    alias(f"{name}_member{suffix}", f"decltype(exactly<{pointer}{tail}>(&P::{name}))")
            assertion(f"is_detected<{name}_member, {full}>", f"{name} is not {shown}")
            if nothrow:
                assertion(f"is_detected<{name}_member_nothrow, {full}>", f"{name} is not noexcept")
            elif own:
                assertion(f"!is_detected<{name}_member_nothrow, {full}>",
                          f"{name} is noexcept, which the model does not say")

        if not ops and len(body) == own_start:
            # A value type (O27): no operation, no contract's trait, nothing held and no member
            # of its own, so what a contract names of it is its template parameters.
            listed.append(f"{part_q}: a value type, checked for its template parameters alone")
        out += ["    " + line if line else "" for chunk in body for line in chunk.split("\n")]
        out += ["    static constexpr bool value = true;", "};"]
        return out, listed


PREAMBLE = """\
/// @file interfaces.h
/// The model's compile check, as generate.py writes it from the model (section 5.7 of the plan).
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_MODEL_INTERFACES_H
#define CATENAE_MODEL_INTERFACES_H

#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <utility>

#include "catenae/fwd.h"

{declarations}

namespace catenae_model {{

struct nonesuch {{}};

template <typename, template <typename> class Op, typename P>
struct detector {{
    using type = nonesuch;
}};

template <template <typename> class Op, typename P>
struct detector<std::void_t<Op<P>>, Op, P> {{
    using type = Op<P>;
}};

template <template <typename> class Op, typename P>
using detected_t = typename detector<void, Op, P>::type;

template <template <typename> class Op, typename P>
inline constexpr bool is_detected = !std::is_same<detected_t<Op, P>, nonesuch>::value;

/// The pointer to member or to function `value` converts to implicitly: the member of that
/// exact type, a base's or one of an overload set. Implicit, not a static_cast, which GCC 13
/// lets add noexcept to a pointer whose function is not.
template <typename T>
T exactly(T value) noexcept;

/// T, named through a template's parameters, so that what it names is looked up when the
/// template is instantiated.
template <typename T, typename...>
struct dependent {{
    using type = T;
}};

/// What a taken value is applied to.
template <typename A>
struct apply_value {{
    void operator()(A /*value*/) const noexcept {{}}
}};

/// What a type the model has no part for derives its specialization from, beside the type: a
/// fixture's or a test's own stage.
struct unmodeled {{
    static constexpr bool value = true;
}};

/// A type the model has no part for and that has not opted out has no specialization, and
/// naming it does not compile.
template <typename T>
struct conforms;
"""


def declarations(g: Generator) -> str:
    out = []
    for namespace, decls in g.declarations.items():
        inner = "\n\n".join(d.replace(namespace + "::", "") for d in decls)
        if namespace == "catenae":
            out.append(f"CATENAE_BEGIN_NAMESPACE\n\n{inner}\n\nCATENAE_END_NAMESPACE")
        else:
            out.append(f"namespace {namespace} {{\n\n{inner}\n\n}} // namespace {namespace}")
    return "\n\n".join(out)


def facts(g: Generator, parts: list[str]) -> None:
    m = g.m
    for p in parts:
        i = g.by_q[p]
        try:
            params = g.template_parameters(i, p)
            ops = g.operations(i, p)
        except Refused as e:
            print(f"{p}: refused: {e}")
            continue
        shown = ", ".join(f"{t['kind']}{'...' if t['pack'] else ''} {t['name']}" + (f" = {t['bound']}" if t["bound"] else "")
                          for t in params)
        print(f"{p}<{shown}> :> {', '.join(m.q(x).split('::')[-1] for x in m.generals(i))}")
        for op in ops:
            sig = ", ".join(f"{'return' if q['result'] else q['direction']} {q['name']} : "
                            f"{m.q(q['type']).split('::')[-1]}{'[*]' if q['many'] else ''}" for q in op["params"])
            flags = " ".join("@" + f for f in op["flags"] if f in ("Static", "Nothrow", "Mutating", "CallForm"))
            print(f"  {op['name']} : {m.q(op['def']).split('::')[-1]}({sig}) {flags}".rstrip()
                  + f", from {op['owner'].split('::')[-1]}")


def main() -> int:
    argv = sys.argv[1:]
    show = argv[0] == "--facts"
    if show:
        argv = argv[1:]
    trait_members = argv[0] == "--trait-members"
    if trait_members:
        argv = argv[1:]
    export, library, *rest = argv
    formatter = None
    if rest and rest[0] == "--format":
        formatter, rest = rest[1], rest[2:]
    g = Generator(json.loads(pathlib.Path(export).read_text()), json.loads(pathlib.Path(library).read_text()),
                  trait_members)
    if show:
        facts(g, rest)
        return 0
    bodies, notes, refused = [], [], []
    for p in rest:
        try:
            body, listed = g.generate(p)
        except Refused as e:
            refused.append(str(e))
            continue
        if body:
            bodies += ["", ""] + body
        notes += listed
    text = (PREAMBLE.format(declarations=declarations(g)) + "\n".join(bodies)
            + "\n\n\n} // namespace catenae_model\n\n#endif // CATENAE_MODEL_INTERFACES_H\n")
    if formatter:
        # The layout clang-format cannot hold (scripts/check_layout.py's), then clang-format's.
        import check_layout  # noqa: PLC0415
        root = pathlib.Path(__file__).resolve().parents[4]
        text = check_layout.fixed(text)
        text = subprocess.run([shutil.which(formatter) or formatter, f"--style=file:{root / '.clang-format'}",
                               "--assume-filename=interfaces.h"], input=text, text=True, capture_output=True,
                              check=True).stdout
    sys.stdout.write(text)
    for n in notes:
        print(f"listed: {n}", file=sys.stderr)
    for r in refused:
        print(f"refused: {r}", file=sys.stderr)
    return 1 if refused else 0


if __name__ == "__main__":
    sys.exit(main())
