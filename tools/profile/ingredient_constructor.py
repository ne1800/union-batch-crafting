"""Print reference fingerprints for named stackable ingredients from a local Gothic DAT."""

import argparse
import hashlib
from pathlib import Path
import re
import struct

from datfile import DatFile


def words(*values):
    return struct.pack("<" + "I" * len(values), *(n & 0xFFFFFFFF for n in values))


LOCALIZED_ITEM_TEXT_FIELDS = {"C_ITEM.NAME", "C_ITEM.DESCRIPTION", "C_ITEM.TEXT"}


def constructor(dat, item, *, ignore_localized_text: bool = False):
    bounds = dat.extent(item)
    if not bounds or item.parent != dat["C_ITEM"].index:
        return None
    start, end = bounds
    body = dat.code[start:end]
    instructions = dat.instructions(start, end)
    if not 0 < len(body) <= 2048 or instructions[-1].opcode != 60:
        return None
    digest = hashlib.sha256(body)
    category = flags = 0
    visual = None
    for pos, ins in enumerate(instructions):
        if ins.opcode not in (3, 5, 9, 60, 64, 65, 70, 72, 245):
            return None
        if ins.opcode == 60 and pos + 1 != len(instructions):
            return None
        if ins.opcode in (9, 70, 72):
            if pos < 2:
                return None
            dest = instructions[pos - 1]
            if dest.opcode not in (65, 245):
                return None
            field = dat.symbols[dest.operand]
            if (
                not field.classvar
                or field.parent != item.parent
                or dest.element >= field.elements
            ):
                return None
            source = instructions[pos - 2]
            if field.name in ("C_ITEM.MAINFLAG", "C_ITEM.FLAGS"):
                if source.opcode == 65 and dat.symbols[source.operand].const:
                    (value,) = dat.symbols[source.operand].content
                elif (
                    field.name == "C_ITEM.FLAGS"
                    and source.opcode == 5
                    and pos >= 4
                    and instructions[pos - 3].opcode == 65
                    and instructions[pos - 4].opcode == 65
                    and dat.symbols[instructions[pos - 3].operand].const
                    and dat.symbols[instructions[pos - 4].operand].const
                ):
                    (left,) = dat.symbols[instructions[pos - 4].operand].content
                    (right,) = dat.symbols[instructions[pos - 3].operand].content
                    value = left | right
                else:
                    return None
                if field.name == "C_ITEM.MAINFLAG":
                    category = value
                else:
                    flags = value
            if field.name == "C_ITEM.EFFECT":
                return None
            if field.name == "C_ITEM.VISUAL":
                if source.opcode != 65:
                    return None
                (visual,) = dat.symbols[source.operand].content
                if not re.fullmatch(
                    rb"[A-Za-z0-9_ .-]{1,63}\.(?:3ds|mms|asc)", visual, re.I
                ):
                    return None
        if ins.opcode not in (65, 245):
            continue
        value = dat.symbols[ins.operand]
        digest.update(words(value.type, value.flags, value.elements))
        if value.classvar and value.parent == item.parent:
            digest.update(words(value.offset))
        elif value.const and value.type == 2 and value.elements == 1:
            digest.update(words(value.content[0]))
        elif value.type == 3 and value.elements == 1 and value.parent == -1:
            (text,) = value.content
            if len(text) > 255:
                return None
            localized_target = (
                ignore_localized_text
                and ins.opcode == 65
                and pos + 2 < len(instructions)
                and instructions[pos + 1].opcode in (65, 245)
                and instructions[pos + 2].opcode == 70
                and dat.symbols[instructions[pos + 1].operand].classvar
                and dat.symbols[instructions[pos + 1].operand].parent == item.parent
                and dat.symbols[instructions[pos + 1].operand].type == 3
                and dat.symbols[instructions[pos + 1].operand].name
                in LOCALIZED_ITEM_TEXT_FIELDS
            )
            if localized_target:
                digest.update(words(0xFFFFFFFF))
            else:
                digest.update(words(len(text)))
                digest.update(text)
        else:
            return None
    # The Edition arrow stack also carries ITEM_BOW.
    arrow = category == 8 and flags == 0x280000 and item.name == "ITRW_ARROW"
    if not visual or category not in (1, 8, 32, 128):
        return None
    if not arrow and (flags & ~0x1000) != 0x200000:
        return None
    return len(body), category, flags, digest.hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("dat", type=Path)
    parser.add_argument("names", nargs="+")
    parser.add_argument(
        "--ignore-localized-text",
        action="store_true",
        help="Omit localized C_ITEM.NAME/DESCRIPTION/TEXT contents from the digest",
    )
    args = parser.parse_args()
    dat = DatFile.parse(args.dat.read_bytes())
    for item in sorted((dat[name] for name in set(args.names)), key=lambda s: s.index):
        proof = constructor(dat, item, ignore_localized_text=args.ignore_localized_text)
        if proof:
            length, category, flags, digest = proof
            extra = "" if flags == 0x200000 else f", 0x{flags:x}u"
            print(
                f'{{{item.index}, {length}, {category}, lhiver::digest_literal("{digest}"){extra}}}, // {item.name}'
            )


if __name__ == "__main__":
    main()
