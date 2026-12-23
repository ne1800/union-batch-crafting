"""Generic-mode classification of production dialogue entries (reference).

Mirrors include/ubc/engine/generic_entry.hpp on a compiled GOTHIC.DAT and
lists every self-dialogue entry of the production stations: the C_INFO
instances of PC_HERO whose condition reads PLAYER_MOBSI_PRODUCTION and,
transitively, the choices their functions add with Info_AddChoice.

Read-only. Prints a JSON summary per station; --entries adds every entry.

    python3 tools/profile/generic_entries.py GOTHIC.DAT [--entries]
"""

from __future__ import annotations

import argparse
from collections import Counter
from dataclasses import dataclass
import json
from pathlib import Path
import struct
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))

from datfile import (  # noqa: E402
    FUNC,
    INSTANCE,
    INT,
    OP_CALL,
    OP_CALL_EXTERNAL,
    OP_JUMP,
    OP_JUMPF,
    OP_PUSH_ARRAY,
    OP_PUSH_INT,
    OP_RET,
    DatFile,
    instruction_size,
)

OP_PUSH_VAR = 65
OP_PUSH_INST = 67
VARIABLE_PUSHES = (OP_PUSH_VAR, OP_PUSH_INST, OP_PUSH_ARRAY)
ASSIGN_OPCODES = {9, 70, 71, 72, 73, 74}
WRITE_OPCODES = ASSIGN_OPCODES | {19, 20, 21, 22}
QUEST_PREFIXES = ("MIS_", "MISSION_", "QUEST_", "LOG_")
ROLES = {
    "INFO_ADDCHOICE": "add_choice",
    "CREATEINVITEM": "create_item",
    "CREATEINVITEMS": "create_item",
    "NPC_REMOVEINVITEM": "remove_item",
    "NPC_REMOVEINVITEMS": "remove_item",
    "AI_STOPPROCESSINFOS": "stop_dialogue",
}
# Same order as ubc::generic_entry::External.
ROLE_NUMBERS = {
    "other": 0,
    "add_choice": 1,
    "create_item": 2,
    "remove_item": 3,
    "stop_dialogue": 4,
}
BLACKLIST_PREFIXES = (
    "SLEEPABIT",
    "SLEEPSACK",
    "BED",
    "PRAYSHRINE",
    "PRAYIDOL",
    "BOOK",
    "CHEST",
)
FUNCTION_BYTES = 32768
CALLEES = 16
NESTED_TARGETS = 256


class Unreadable(Exception):
    """The scan could not read a function completely."""


def external_role(name: str) -> str:
    return ROLES.get(name.upper(), "other")


def blacklisted_station(name: str) -> bool:
    name = name.upper()
    if name.startswith("MOBSI_"):
        name = name[len("MOBSI_") :]
    return name.startswith(BLACKLIST_PREFIXES) or "HACKEN" in name


def _instruction_size(code: bytes, position: int) -> int:
    if not 0 <= position < len(code):
        raise Unreadable(f"code offset {position}")
    size = instruction_size(code[position])
    if not size or position + size > min(len(code), 0xFFFFFFFF):
        raise Unreadable(f"instruction at {position}")
    return size


def _scan(
    dat: DatFile, start: int, facts: set[str], check_quest_writes: bool
) -> tuple[list[int], int, set[int]]:
    """Direct callees, exclusive end and instruction boundaries of one body."""
    code, used, furthest, callees = dat.code, 0, start, []
    starts, targets = set(), set()
    variable = None
    while used < FUNCTION_BYTES:
        position = start + used
        size = _instruction_size(code, position)
        opcode = code[position]
        if size > FUNCTION_BYTES - used:
            raise Unreadable(f"instruction at {position}")
        starts.add(position)
        operand = struct.unpack_from("<I", code, position + 1)[0] if size > 1 else 0
        if check_quest_writes and variable is not None and opcode in WRITE_OPCODES:
            name = _name(dat, variable)
            if not name or name.upper().startswith(QUEST_PREFIXES):
                raise Unreadable(f"unsafe assignment at {position}")
        variable = operand if opcode in VARIABLE_PUSHES else None
        if opcode in (OP_JUMP, OP_JUMPF):
            if not start <= operand < start + FUNCTION_BYTES:
                raise Unreadable(f"jump outside function at {position}")
            targets.add(operand)
            furthest = max(furthest, operand)
        elif opcode == OP_CALL_EXTERNAL:
            name = dat.symbols[operand].name if operand < len(dat.symbols) else ""
            role = external_role(name)
            if role != "other":
                facts.add(role)
        elif opcode == OP_CALL:
            if operand >= len(code):
                raise Unreadable(f"call outside code at {position}")
            if operand not in callees:
                callees.append(operand)
        used += size
        if opcode == OP_RET and position + size > furthest:
            if not targets <= starts:
                raise Unreadable(f"jump into an operand in function at {start}")
            return callees, position + size, starts
    raise Unreadable(f"function at {start} exceeds {FUNCTION_BYTES} bytes")


def classify(
    dat: DatFile, start: int, end_text: bool, *, check_quest_writes: bool = False
) -> dict[str, object]:
    """Optionally apply the unprofiled adapter's assignment filter."""
    verdict = dict(
        kind="unreadable", creates=False, removes=False, closes_station=False
    )
    if end_text:
        verdict["kind"] = "ending"
        return verdict
    own: set[str] = set()
    called: set[str] = set()
    try:
        callees, end, starts = _scan(dat, start, own, check_quest_writes)
        if len(callees) > CALLEES:
            return verdict
        bodies = [(start, end)]
        nested: set[int] = set()
        for callee in callees:
            targets, end, boundaries = _scan(dat, callee, called, check_quest_writes)
            if any(callee < hi and lo < end for lo, hi in bodies):
                return verdict
            bodies.append((callee, end))
            starts.update(boundaries)
            nested.update(targets)
            if len(nested) > NESTED_TARGETS:
                return verdict
        # A target can fall inside a body scanned later or overlap another
        # nested target. Decode only the first instruction at this depth.
        for target in nested:
            size = _instruction_size(dat.code, target)
            if target not in starts and any(lo <= target < hi for lo, hi in bodies):
                return verdict
            if any(
                i in starts or i in nested for i in range(target + 1, target + size)
            ):
                return verdict
    except Unreadable:
        return verdict
    both = own | called
    verdict.update(
        creates="create_item" in both,
        removes="remove_item" in both,
        closes_station="stop_dialogue" in both,
    )
    if "add_choice" in both:
        verdict["kind"] = "navigation"
    elif verdict["creates"] or verdict["removes"]:
        verdict["kind"] = "crafting"
    else:
        verdict["kind"] = "other"
    return verdict


def _text(content: object) -> bytes | None:
    value = content[0] if isinstance(content, list) and content else content
    return value if isinstance(value, bytes) else None


def _body(dat: DatFile, start: int) -> list:
    symbol = dat.entry(start)
    extent = dat.extent(symbol) if symbol else None
    return dat.instructions(*extent) if extent else []


def _symbol(dat: DatFile, index: int):
    """Symbol at index, None outside the table (operands are signed)."""
    return dat.symbols[index] if 0 <= index < len(dat.symbols) else None


def _name(dat: DatFile, index: int) -> str:
    symbol = _symbol(dat, index)
    return symbol.name if symbol else ""


def _fields(dat: DatFile, instance) -> dict[str, tuple[int, int]]:
    """C_INFO fields set by an instance constructor: name -> (opcode, operand)."""
    fields, stack = {}, []
    for instruction in _body(dat, instance.address):
        if instruction.opcode == OP_PUSH_INT or instruction.opcode in VARIABLE_PUSHES:
            stack.append(instruction)
        elif instruction.opcode in ASSIGN_OPCODES and len(stack) >= 2:
            field = _name(dat, stack[-1].operand).rsplit(".", 1)[-1]
            fields[field] = (stack[-2].opcode, stack[-2].operand)
            stack.clear()
        else:
            stack.clear()
    return fields


@dataclass(frozen=True)
class Entry:
    kind: str  # info or choice
    name: str
    function: int
    text: bytes | None
    station: str


def _added_choices(dat: DatFile, body: list) -> list[tuple[int, bytes | None]]:
    """Info_AddChoice calls in body: (choice function, choice text)."""
    found = []
    for k, instruction in enumerate(body):
        if (
            k < 2
            or instruction.opcode != OP_CALL_EXTERNAL
            or _name(dat, instruction.operand) != "INFO_ADDCHOICE"
        ):
            continue
        target, label = body[k - 1], body[k - 2]
        function = _symbol(dat, target.operand)
        if target.opcode != OP_PUSH_INT or not function or function.type != FUNC:
            continue
        text_symbol = (
            _symbol(dat, label.operand) if label.opcode == OP_PUSH_VAR else None
        )
        found.append(
            (target.operand, _text(text_symbol.content) if text_symbol else None)
        )
    return found


def production_entries(dat: DatFile) -> list[Entry]:
    hero = dat["PC_HERO"].index
    production = dat["PLAYER_MOBSI_PRODUCTION"].index
    entries: list[Entry] = []
    for symbol in dat.symbols:
        if (
            symbol.type != INSTANCE
            or symbol.address is None
            or dat.class_of(symbol.index) != "C_INFO"
        ):
            continue
        fields = _fields(dat, symbol)
        npc, condition, information = (
            fields.get("NPC"),
            fields.get("CONDITION"),
            fields.get("INFORMATION"),
        )
        if not npc or npc[1] != hero or not condition or not information:
            continue
        if condition[0] != OP_PUSH_INT or information[0] != OP_PUSH_INT:
            continue
        condition_symbol = _symbol(dat, condition[1])
        if not condition_symbol or not _symbol(dat, information[1]):
            continue
        reads = [
            i.operand
            for i in _body(dat, condition_symbol.address)
            if i.opcode == OP_PUSH_VAR
        ]
        if production not in reads:
            continue
        station = next(
            (_name(dat, i) for i in reads if _name(dat, i).startswith("MOBSI_")),
            "",
        )
        description = fields.get("DESCRIPTION")
        described = _symbol(dat, description[1]) if description else None
        text = (
            _text(described.content)
            if described and description[0] == OP_PUSH_VAR
            else None
        )
        entries.append(Entry("info", symbol.name, information[1], text, station))
    seen = {entry.function for entry in entries}
    queue = list(entries)
    while queue:
        parent = queue.pop()
        own = _body(dat, dat.symbols[parent.function].address)
        # Choices added by the entry itself or by a direct callee, as in
        # classify(): the Beliar idol upgrade adds its choices in a helper.
        bodies = [own] + [_body(dat, i.operand) for i in own if i.opcode == OP_CALL]
        for body in bodies:
            for target, label in _added_choices(dat, body):
                if target in seen:
                    continue
                seen.add(target)
                choice = Entry(
                    "choice", _name(dat, target), target, label, parent.station
                )
                entries.append(choice)
                queue.append(choice)
    return entries


def end_texts(dat: DatFile) -> set[bytes]:
    return {
        text
        for name in ("DIALOG_ENDE", "DIALOG_BACK")
        if name in dat.by_name and (text := _text(dat[name].content)) is not None
    }


def evaluate(
    dat: DatFile, *, check_quest_writes: bool = False
) -> list[dict[str, object]]:
    ends = end_texts(dat)
    rows = []
    for entry in production_entries(dat):
        start = dat.symbols[entry.function].address
        verdict = (
            classify(
                dat, start, entry.text in ends, check_quest_writes=check_quest_writes
            )
            if start is not None
            else dict(
                kind="unreadable", creates=False, removes=False, closes_station=False
            )
        )
        rows.append(
            dict(
                entry=entry.kind,
                name=entry.name,
                station=entry.station,
                blacklisted=blacklisted_station(entry.station),
                start=start,
                end_text=entry.text in ends,
                **verdict,
            )
        )
    return rows


def production_value(dat: DatFile, station: str) -> int | None:
    symbol = dat.by_name.get(station)
    if not symbol or symbol.type != INT or not symbol.const or symbol.elements != 1:
        return None
    return symbol.content[0]


def summary(dat: DatFile, rows: list[dict[str, object]]) -> dict[str, object]:
    stations: dict[str, Counter] = {}
    for row in rows:
        counter = stations.setdefault(str(row["station"]), Counter())
        counter[str(row["kind"])] += 1
        if row["kind"] == "crafting":
            counter["closes_station" if row["closes_station"] else "stays"] += 1
    totals = Counter(str(row["kind"]) for row in rows if not row["blacklisted"])
    return dict(
        sha256=dat.sha256,
        size=dat.size,
        entries=len(rows),
        crafting_outside_blacklist=totals["crafting"],
        totals_outside_blacklist=dict(sorted(totals.items())),
        stations={
            name: dict(
                production=production_value(dat, name),
                blacklisted=blacklisted_station(name),
                **dict(sorted(c.items())),
            )
            for name, c in sorted(stations.items())
        },
    )


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("dat", type=Path, help="compiled GOTHIC.DAT (read-only)")
    parser.add_argument("--entries", action="store_true", help="list every entry")
    args = parser.parse_args(argv)
    dat = DatFile.load(args.dat)
    rows = evaluate(dat)
    result = summary(dat, rows)
    if args.entries:
        result["rows"] = rows
    print(json.dumps(result, indent=2, ensure_ascii=False, default=str))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
