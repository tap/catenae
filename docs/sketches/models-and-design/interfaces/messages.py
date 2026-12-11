#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""Check 9 as amended by choice F of the audit: who calls what, from which thread (throwaway).

    python3 messages.py EXPORT [ROOT]

For each occurrence definition that holds messages, each message is held to these rules:

1. It is sent by a thread: a lifeline typed by CatenaeThreads::Thread, at the top of the
   interaction.
2. Its target is an operation of the receiver (OpenSysML resolves `to lifeline.operation`, and
   refuses a name the receiver has not), and the definition it is `of` is that operation's
   (OpenSysML does not check this).
3. A static operation (@Static) is sent to a type-level lifeline (@TypeLevel), and only a static
   one is.
4. A receiver that a thread holds is called by that thread alone; any other receiver is a
   junction, a mailbox or a type: a call from one thread to another goes through a junction or a
   mailbox.
5. Each side (@Side) of a junction or a mailbox is called from one thread. Whether its two sides
   are one thread is the interaction's (the maintainer's answer to O25): the battery runs two
   clocks on one thread.
6. Successions (`first a then b;`) order the messages partially (O26): each thread's messages in
   one sequence, none following itself, and an order between two threads only where a value
   passes, a succession from a call of a junction or a mailbox to a call of the same one, or one
   the other successions already imply. Two
   threads' messages that no such succession orders are drawn side by side and stated as
   unordered. Whether the later call receives that value is not read.
7. It names the requirements whose tests pin it (@Pinned), each a requirement of ROOT's
   requirements/*.sdoc where ROOT is given. Whether a requirement pins this call and not another
   is not read: a name that exists passes.
8. A message is held by an interaction, an occurrence definition: one held anywhere else is
   refused, not skipped.

It prints each message as read and each finding, and exits 1 on any finding.
"""
import json
import pathlib
import re
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[4] / "scripts"))
from check_model import Model, ident  # noqa: E402

THREAD = "CatenaeThreads::Thread"
JUNCTION = "CatenaeContracts::Junction"
MAILBOX = "CatenaeContracts::Mailbox"


def read(m: Model, known: set[str] | None = None) -> tuple[list[dict], list[str], list[str]]:
    """Each interaction as read, in the order its successions give where they give one; the
    lines it prints; and the findings."""
    failures: list[str] = []
    printed: list[str] = []
    interactions: list[dict] = []

    def lineage(i: str) -> list[str]:
        order, todo = [], [i]
        while todo:
            x = todo.pop(0)
            if x and x not in order and x in m.by_id:
                order.append(x)
                todo += m.generals(x)
        return order

    def redefined(i: str) -> str | None:
        for rel in m.relationships(i):
            if rel.get("@type") == "Redefinition":
                return ident(rel.get("redefinedFeature"))
        return None

    def defining(i: str) -> str | None:
        seen = set()
        while i and i not in seen:
            seen.add(i)
            if m.typing(i):
                return m.typing(i)
            i = redefined(i)
        return None

    def flags(i: str) -> dict:
        out: dict = {}
        x = i
        seen = set()
        while x and x not in seen:
            seen.add(x)
            out = {**m.metadata(x), **out}
            d = m.typing(x)
            if d:
                out = {**m.metadata(d), **out}
            x = redefined(x)
        return out

    def end(message: str, k: int) -> list[str]:
        """A message's k-th end as the chain of features it names, the lifeline first."""
        ends = [c for rel, c in m.children(message) if rel.get("@type") == "ParameterMembership"]
        e = ends[k]
        for rel in m.relationships(e["@id"]):
            if rel.get("@type") == "ReferenceSubsetting":
                f = ident(rel.get("referencedFeature"))
                chain = [ident(x) for x in m.by_id.get(f, {}).get("chainingFeature") or []]
                return chain or [f]
        return []

    for kind in ("FlowUsage", "SuccessionFlowUsage"):
        for msg in m.of(kind):
            owner = m.by_id.get(m.parent.get(msg["@id"], ""), {})
            if owner.get("@type") != "OccurrenceDefinition":
                failures.append(f"8: {m.q(msg['@id'])} is a message held by {m.q(owner.get('@id', '')) or '?'}, "
                                "which is not an interaction")
    for occ in m.of("OccurrenceDefinition"):
        o = occ["@id"]
        lifelines = {c["@id"]: c for _, c in m.children(o) if c.get("@type") == "PartUsage"}
        messages = [c for _, c in m.children(o) if c.get("@type") in ("FlowUsage", "SuccessionFlowUsage")]
        if not messages:
            continue
        name = m.q(o)
        sides: dict[tuple[str, str], set[str]] = {}
        read_messages: dict[str, dict] = {}
        passes: set[str] = set()
        for msg in messages:
            label = f"{name}::{m.name(msg)}"
            source, target = end(msg["@id"], 0), end(msg["@id"], 1)
            sender = source[0] if len(source) == 1 else None
            if sender not in lifelines or THREAD not in [m.q(x) for x in lineage(m.typing(sender) or "")]:
                failures.append(f"1: {label} is not sent by a thread at the top of {name}")
            if len(target) < 2:
                failures.append(f"2: {label} is sent to {'.'.join(m.name(m.by_id.get(t, {})) or '?' for t in target)}, "
                                "not to an operation of a lifeline")
                continue
            operation = target[-1]
            receiver = target[-2]
            payload = [m.typing(c["@id"]) for _, c in m.children(msg["@id"]) if c.get("@type") == "PayloadFeature"]
            op_def = defining(operation)
            if not payload or payload[0] != op_def:
                failures.append(f"2: {label} is of {m.q(payload[0]) if payload else 'nothing'}, and "
                                f"{m.q(operation)} is {m.q(op_def)}")
            f = flags(operation)
            type_level = "TypeLevel" in m.metadata(receiver)
            if ("Static" in f) != type_level:
                failures.append(f"3: {label}: {m.name(m.by_id[operation])} is {'' if 'Static' in f else 'not '}static, "
                                f"and {m.name(m.by_id[receiver])} is {'' if type_level else 'not '}a type-level lifeline")
            held_by = target[0] if len(target) > 2 else None
            kinds = [m.q(x) for x in lineage(m.typing(receiver) or "")]
            if held_by is not None:
                if held_by != sender:
                    failures.append(f"4: {label}: {m.name(m.by_id[receiver])} is held by {m.name(m.by_id[held_by])}"
                                    f" and called from {m.name(m.by_id.get(sender, {})) or '?'}")
            elif not (type_level or JUNCTION in kinds or MAILBOX in kinds):
                failures.append(f"4: {label}: {m.name(m.by_id[receiver])} is held by no thread and is neither a "
                                "junction, a mailbox nor a type: a call between threads goes through one")
            if JUNCTION in kinds or MAILBOX in kinds:
                passes.add(".".join(m.name(m.by_id.get(t, {})) or "?" for t in target[:-1]))
            side = (f.get("Side", {}).get("side") or [None])[0]
            if side and sender:
                sides.setdefault((receiver, side), set()).add(sender)
            if "Pinned" not in m.metadata(msg["@id"]):
                failures.append(f"7: {label} names no requirement that pins it")
            elif known is not None:
                for r in m.metadata(msg["@id"]).get("Pinned", {}).get("requirements") or []:
                    if str(r) not in known:
                        failures.append(f"7: {label} is pinned by {r}, which no requirements/*.sdoc holds")
            printed.append(f"  {label}: {m.name(m.by_id.get(sender, {}))} -> "
                           f"{'.'.join(m.name(m.by_id.get(t, {})) or '?' for t in target)}"
                           + (f" ({side})" if side else "") + (" (static)" if "Static" in f else ""))
            read_messages[msg["@id"]] = {
                "name": m.name(msg), "from": m.name(m.by_id.get(sender, {})),
                "to": ".".join(m.name(m.by_id.get(t, {})) or "?" for t in target[:-1]),
                "to_type": m.q(m.typing(receiver)), "type_level": type_level, "operation": m.name(m.by_id.get(operation, {})),
                "definition": op_def,
                "pinned": [str(r) for r in m.metadata(msg["@id"]).get("Pinned", {}).get("requirements") or []]}
        for (receiver, side), senders in sorted(sides.items()):
            if len(senders) > 1:
                failures.append(f"5: {name}: the {side} side of {m.name(m.by_id[receiver])} is called from "
                                f"{len(senders)} threads")
        # The order: successions over the messages, partial (O26): one sequence per thread.
        ids = {msg["@id"] for msg in messages}
        after: dict[str, set[str]] = {i: set() for i in ids}
        for _, c in m.children(o):
            if c.get("@type") == "SuccessionAsUsage":
                s = ident(c.get("sourceFeature"))
                targets = c.get("targetFeature") or []
                for t in targets if isinstance(targets, list) else [targets]:
                    if s in ids and ident(t) in ids:
                        after[s].add(ident(t))
        reach = {i: set() for i in ids}
        for i in ids:
            todo = list(after[i])
            while todo:
                x = todo.pop()
                if x not in reach[i]:
                    reach[i].add(x)
                    todo += list(after[x])
        before = len(failures)
        thread = {i: read_messages[i]["from"] for i in ids if i in read_messages}
        through = {i: read_messages[i]["to"] for i in ids if i in read_messages}
        for a in sorted(ids):
            if a in reach[a]:
                failures.append(f"6: {name}: {m.name(m.by_id[a])} follows itself")
            for b in sorted(after[a]):
                implied = any(b in reach[c] for c in after[a] if c != b)
                if thread.get(a) != thread.get(b) and not implied and not (through.get(a) == through.get(b)
                                                                           and through.get(a) in passes):
                    failures.append(f"6: {name}: {m.name(m.by_id[a])} and {m.name(m.by_id[b])} are ordered between "
                                    "threads, and no value passes between them through a junction or a mailbox")
            for b in sorted(ids):
                if a < b and thread.get(a) == thread.get(b) and b not in reach[a] and a not in reach[b]:
                    failures.append(f"6: {name}: {m.name(m.by_id[a])} and {m.name(m.by_id[b])} of "
                                    f"{thread.get(a) or '?'} are not ordered")
        printed.append(f"{name}: {len(messages)} messages, {sum(len(v) for v in after.values())} successions")
        # Drawn in an order the successions allow, the declaration's where they leave it open; each
        # message carries the other threads' messages it follows, directly or not.
        declared = [msg["@id"] for msg in messages]
        order, placed = [], set()
        while len(order) < len(declared):
            ready = [i for i in declared if i not in placed and not any(i in after[j] for j in declared if j not in placed)]
            if not ready:  # a cycle, refused above: the rest in the declaration's order
                ready = [i for i in declared if i not in placed]
            order.append(ready[0])
            placed.add(ready[0])
        for i in order:
            if i in read_messages:
                read_messages[i]["after"] = [read_messages[j]["name"] for j in order
                                             if j in read_messages and i in reach[j] and thread.get(j) != thread.get(i)
                                             and not any(k != j and i in reach[k] and k in reach[j] for k in ids)]
        interactions.append({"name": name, "ordered": len(failures) == before,
                             "messages": [read_messages[i] for i in order if i in read_messages]})
    return interactions, printed, failures


def main() -> int:
    m = Model(json.loads(pathlib.Path(sys.argv[1]).read_text()))
    known = None
    if len(sys.argv) > 2:
        known = {u for f in pathlib.Path(sys.argv[2], "requirements").glob("*.sdoc")
                 for u in re.findall(r"(?m)^UID: (\S+)", f.read_text())}
    _, printed, failures = read(m, known)
    for line in printed:
        print(line)
    for line in failures:
        print("FAIL " + line)
    print(f"messages: {len(failures)} failures")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
