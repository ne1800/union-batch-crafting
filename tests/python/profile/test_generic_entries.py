"""Portable checks of the generic-mode entry reference on a synthetic script."""

from pathlib import Path
import os
import random
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from unittest import mock

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "tools/profile"))
import generic_entries as ge  # noqa: E402
from datfile import CLASS, EXTERNAL, FUNC, INSTANCE, INT, STRING, DatFile, Symbol  # noqa: E402


class Script:
    """Builds a tiny compiled script with one production station."""

    def __init__(self) -> None:
        self.symbols: list[Symbol] = []
        self.code = bytearray()

    def symbol(
        self,
        name: str,
        type_: int,
        content: object = 0,
        flags: int = 0,
        parent: int = -1,
    ) -> int:
        index = len(self.symbols)
        self.symbols.append(Symbol(index, name, 0, 1, type_, flags, content, parent))
        return index

    def op(self, opcode: int, operand: int | None = None) -> None:
        self.code.append(opcode)
        if operand is not None:
            self.code += struct.pack("<I", operand)

    def function(self, name: str, body) -> int:
        index = self.symbol(name, FUNC, len(self.code))
        body()
        self.op(60)
        return index

    def build(self) -> DatFile:
        dat = DatFile(50, self.symbols, bytes(self.code), len(self.code), "synthetic")
        dat._index()
        return dat


def station_script(
    entry_text: bytes = b"Schwert schmieden",
) -> tuple[DatFile, dict[str, int]]:
    s = Script()
    ext = {
        name: s.symbol(name, FUNC, flags=EXTERNAL)
        for name in (
            "INFO_ADDCHOICE",
            "CREATEINVITEMS",
            "NPC_REMOVEINVITEMS",
            "AI_STOPPROCESSINFOS",
        )
    }
    c_info = s.symbol("C_INFO", CLASS)
    fields = {
        name: s.symbol(f"C_INFO.{name}", INT)
        for name in ("NPC", "CONDITION", "INFORMATION", "DESCRIPTION")
    }
    hero = s.symbol("PC_HERO", INSTANCE, content=None)
    production = s.symbol("PLAYER_MOBSI_PRODUCTION", INT)
    station = s.symbol("MOBSI_SMITHWEAPON", INT, [1], flags=1)
    s.symbol("DIALOG_ENDE", STRING, [b"ENDE"])
    s.symbol("DIALOG_BACK", STRING, [b"ZUR\xdcCK"])
    text = s.symbol("\xff10000", STRING, [entry_text])
    choice_text = s.symbol("\xff10001", STRING, [b"Zweimal"])

    def call(name: str) -> None:
        s.op(64, 1)
        s.op(62, ext[name])

    give = s.function(
        "B_GIVE", lambda: (call("NPC_REMOVEINVITEMS"), call("CREATEINVITEMS"))
    )
    end_dialogue = s.function("B_END", lambda: call("AI_STOPPROCESSINFOS"))
    choice = s.function(
        "PC_SWORD_TWO",
        lambda: (
            s.op(61, s.symbols[give].content),
            s.op(61, s.symbols[end_dialogue].content),
        ),
    )
    condition = s.function(
        "PC_SWORD_CONDITION",
        lambda: (s.op(65, production), s.op(65, station), s.op(16)),
    )
    information = s.function(
        "PC_SWORD_INFO",
        lambda: (
            s.op(64, 0),
            s.op(65, choice_text),
            s.op(64, choice),
            s.op(62, ext["INFO_ADDCHOICE"]),
        ),
    )
    direct = s.function("PC_SWORD_DIRECT", lambda: call("CREATEINVITEMS"))

    def constructor() -> None:
        for value, field, assign in (
            (hero, "NPC", 9),
            (condition, "CONDITION", 72),
            (information, "INFORMATION", 72),
        ):
            s.op(64, value)
            s.op(65, fields[field])
            s.op(assign)
        s.op(65, text)
        s.op(65, fields["DESCRIPTION"])
        s.op(70)

    s.symbol("PC_SWORD", INSTANCE, len(s.code), parent=c_info)
    constructor()
    s.op(60)
    return s.build(), dict(
        choice=choice, information=information, direct=direct, give=give
    )


class GenericEntries(unittest.TestCase):
    def test_entries_and_verdicts(self) -> None:
        dat, _ = station_script()
        rows = {row["name"]: row for row in ge.evaluate(dat)}
        self.assertEqual(set(rows), {"PC_SWORD", "PC_SWORD_TWO"})
        self.assertEqual(rows["PC_SWORD"]["kind"], "navigation")
        self.assertEqual(rows["PC_SWORD"]["station"], "MOBSI_SMITHWEAPON")
        two = rows["PC_SWORD_TWO"]
        self.assertEqual(two["entry"], "choice")
        self.assertEqual(two["station"], "MOBSI_SMITHWEAPON")
        self.assertEqual(
            (two["kind"], two["creates"], two["removes"], two["closes_station"]),
            ("crafting", True, True, True),
        )
        summary = ge.summary(dat, list(rows.values()))
        self.assertEqual(summary["crafting_outside_blacklist"], 1)
        self.assertEqual(summary["stations"]["MOBSI_SMITHWEAPON"]["production"], 1)

    def test_end_text(self) -> None:
        dat, _ = station_script(b"ENDE")
        rows = {row["name"]: row for row in ge.evaluate(dat)}
        self.assertEqual(rows["PC_SWORD"]["kind"], "ending")
        self.assertEqual(rows["PC_SWORD_TWO"]["kind"], "crafting")

    def test_depth_and_failures(self) -> None:
        dat, names = station_script()
        start = dat.symbols[names["direct"]].address
        self.assertEqual(ge.classify(dat, start, False)["kind"], "crafting")
        self.assertEqual(ge.classify(dat, start, True)["kind"], "ending")
        self.assertEqual(
            ge.classify(dat, len(dat.code) + 4, False)["kind"], "unreadable"
        )
        broken = DatFile(50, dat.symbols, dat.code[: start + 3], start + 3, "cut")
        broken._index()
        self.assertEqual(ge.classify(broken, start, False)["kind"], "unreadable")

    def test_quest_writes(self) -> None:
        for opcode in (9, 19, 20, 21, 22, 70, 71, 72, 73, 74):
            for push in (65, 245):
                with self.subTest(opcode=opcode, push=push):
                    s = Script()
                    create = s.symbol("CreateInvItems", FUNC, flags=EXTERNAL)
                    dest = s.symbol("Quest_State", STRING)
                    s.op(push, dest)
                    if push == 245:
                        s.op(0)  # Array element.
                    s.op(opcode)
                    s.op(60)
                    start = len(s.code)
                    s.op(62, create)
                    s.op(61, 0)
                    s.op(60)
                    dat = s.build()
                    self.assertEqual(ge.classify(dat, start, False)["kind"], "crafting")
                    verdict = ge.classify(dat, start, False, check_quest_writes=True)
                    self.assertEqual(verdict["kind"], "unreadable")

    def test_quest_instance_assignment(self) -> None:
        for source, target, expected in (
            ("other", "QUEST_Target", "unreadable"),
            ("QUEST_Source", "other", "crafting"),
        ):
            with self.subTest(target=target):
                s = Script()
                s.op(67, s.symbol(source, INSTANCE))
                s.op(67, s.symbol(target, INSTANCE))
                s.op(74)
                s.op(60)
                start = len(s.code)
                s.op(62, s.symbol("CreateInvItems", FUNC, flags=EXTERNAL))
                s.op(61, 0)
                s.op(60)
                dat = s.build()
                self.assertEqual(ge.classify(dat, start, False)["kind"], "crafting")
                verdict = ge.classify(dat, start, False, check_quest_writes=True)
                self.assertEqual(verdict["kind"], expected)

    def test_quest_read_and_ordinary_write(self) -> None:
        s = Script()
        create = s.symbol("CreateInvItems", FUNC, flags=EXTERNAL)
        s.op(65, s.symbol("QUEST_Source", STRING))
        s.op(65, s.symbol("copy", STRING))
        s.op(70)
        s.op(62, create)
        s.op(60)
        verdict = ge.classify(s.build(), 0, False, check_quest_writes=True)
        self.assertEqual(verdict["kind"], "crafting")

    def test_names(self) -> None:
        self.assertEqual(ge.external_role("Npc_RemoveInvItem"), "remove_item")
        self.assertEqual(ge.external_role("B_GiveInvItems"), "other")
        for name in (
            "MOBSI_GOLDHACKEN",
            "goldhacken_s1",
            "PRAYSHRINE_S1",
            "BEDHIGH",
            "CHESTBIG",
        ):
            self.assertTrue(ge.blacklisted_station(name), name)
        for name in (
            "MOBSI_SMITHWEAPON",
            "POTIONALCHEMY_S1",
            "MOBSI_",
            "",
            "MOBSI_BOWS",
        ):
            self.assertFalse(ge.blacklisted_station(name), name)

    def test_role_numbers_follow_the_cpp_enum(self) -> None:
        header = (ROOT / "include/ubc/engine/generic_entry.hpp").read_text()
        match = re.search(r"enum class External : std::uint8_t \{([^}]*)\}", header)
        self.assertIsNotNone(match)
        order = [name.strip() for name in match.group(1).split(",") if name.strip()]
        self.assertEqual(order, sorted(ge.ROLE_NUMBERS, key=ge.ROLE_NUMBERS.get))
        cpp_prefixes = re.search(r"prefixes\{\s*\{([^}]*)\}\}", header).group(1)
        self.assertEqual(
            tuple(re.findall(r'"([A-Z]+)"', cpp_prefixes)), ge.BLACKLIST_PREFIXES
        )


EXTERNAL_NAMES = [
    "X",
    "INFO_ADDCHOICE",
    "CREATEINVITEMS",
    "NPC_REMOVEINVITEMS",
    "AI_STOPPROCESSINFOS",
    "PRINT",
]


def code_dat(code: bytes) -> DatFile:
    """A script with external functions at indices 1-5 and the given code."""
    symbols = [
        Symbol(i, name, 0, 1, FUNC, EXTERNAL, 0, -1)
        for i, name in enumerate(EXTERNAL_NAMES)
    ]
    dat = DatFile(50, symbols, bytes(code), len(code), "code")
    dat._index()
    return dat


class Code:
    """Raw bytecode builder, the Python twin of Code in generic_entry_tests.cpp."""

    def __init__(self) -> None:
        self.bytes = bytearray()

    def here(self) -> int:
        return len(self.bytes)

    def op(self, opcode: int, operand: int | None = None) -> int:
        at = self.here()
        self.bytes.append(opcode)
        if operand is not None:
            self.bytes += struct.pack("<I", operand)
        return at

    def external(self, index: int) -> None:
        self.op(64, 7)
        self.op(62, index)

    def function(self, *externals: int) -> int:
        at = self.here()
        for index in externals:
            self.external(index)
        self.op(60)
        return at

    def kind(self, start: int, end_text: bool = False) -> str:
        return ge.classify(code_dat(self.bytes), start, end_text)["kind"]


ADD, CREATE, REMOVE, STOP, PRINT = 1, 2, 3, 4, 5


class SyntheticCode(unittest.TestCase):
    def test_helper_call_targets(self) -> None:
        c = Code()
        c.external(CREATE)
        helper = c.op(61, 0)
        c.op(60)
        struct.pack_into("<I", c.bytes, helper + 1, c.here())
        nested = c.op(61, 0)
        c.op(60)
        for target, expected in (
            (c.here() - 1, "crafting"),
            (c.here(), "unreadable"),
            (0xFFFFFFFF, "unreadable"),
        ):
            with self.subTest(target=target):
                struct.pack_into("<I", c.bytes, nested + 1, target)
                self.assertEqual(c.kind(0), expected)
        struct.pack_into("<I", c.bytes, nested + 1, c.here())
        c.op(10)
        self.assertEqual(c.kind(0), "unreadable")
        c.bytes[-1] = 245
        c.bytes.extend(bytes(4))
        self.assertEqual(c.kind(0), "unreadable")
        c.bytes[-5] = 64
        self.assertEqual(c.kind(0), "crafting")

    def test_nested_call_boundaries(self) -> None:
        c = Code()
        earlier = c.function(PRINT)
        helper = c.op(61, 0)
        again = c.op(61, 0)
        c.op(60)
        later = c.function(CREATE)
        entry = c.here()
        for target in (earlier, helper, later):
            c.op(61, target)
        c.op(60)
        for target in (earlier, helper, later, entry):
            with self.subTest(target=target):
                struct.pack_into("<I", c.bytes, helper + 1, target + 5)
                self.assertEqual(c.kind(entry), "crafting")
                struct.pack_into("<I", c.bytes, helper + 1, target + 2)
                self.assertEqual(c.kind(entry), "unreadable")
        deep = c.op(64, 0)
        for a, b, expected in (
            (deep, deep, "crafting"),
            (deep, deep + 1, "unreadable"),
            (deep + 1, deep, "unreadable"),
        ):
            with self.subTest(a=a, b=b):
                struct.pack_into("<I", c.bytes, helper + 1, a)
                struct.pack_into("<I", c.bytes, again + 1, b)
                self.assertEqual(c.kind(entry), expected)

    def test_nested_target_budget(self) -> None:
        c = Code()
        for _ in range(257):
            c.op(60)
        helper = c.here()
        for target in range(256, 0, -1):
            c.op(61, target)
        last = c.op(61, 1)
        c.op(60)
        entry = c.op(61, helper)
        c.op(60)
        self.assertEqual(c.kind(entry), "other")
        struct.pack_into("<I", c.bytes, last + 1, 0)
        self.assertEqual(c.kind(entry), "unreadable")

    def test_depth(self) -> None:
        c = Code()
        give = c.function(REMOVE, CREATE)
        deep = c.here()
        c.op(61, give)
        c.op(60)
        only_deep = c.here()
        c.op(61, deep)
        c.op(60)
        menu = c.function(ADD)
        helper_menu = c.here()
        c.op(61, menu)
        c.external(CREATE)
        c.op(60)
        self.assertEqual(c.kind(deep), "crafting")
        self.assertEqual(c.kind(only_deep), "other")
        self.assertEqual(c.kind(helper_menu), "navigation")

    def test_early_return_and_jumps(self) -> None:
        c = Code()
        start = c.here()
        c.op(64, 1)
        branch = c.op(76, 0)
        c.op(60)
        c.bytes[branch + 1 : branch + 5] = struct.pack("<I", c.here())
        c.external(CREATE)
        c.op(60)
        c.op(60)
        self.assertEqual(c.kind(start), "crafting")
        out = Code()
        out.op(75, 0x7FFFFFFF)
        out.op(60)
        self.assertEqual(out.kind(0), "unreadable")

    def test_limits(self) -> None:
        c = Code()
        start = c.function(PRINT, PRINT, CREATE)  # 31 bytes
        with mock.patch.object(ge, "FUNCTION_BYTES", 10):
            self.assertEqual(c.kind(start), "unreadable")
        with mock.patch.object(ge, "FUNCTION_BYTES", 31):
            self.assertEqual(c.kind(start), "crafting")
        many = Code()
        helpers = [many.function(PRINT) for _ in range(4)]
        entry = many.here()
        for helper in helpers + helpers[:1]:
            many.op(61, helper)
        many.op(60)
        with mock.patch.object(ge, "CALLEES", 4):
            self.assertEqual(many.kind(entry), "other")
        with mock.patch.object(ge, "CALLEES", 3):
            self.assertEqual(many.kind(entry), "unreadable")

    def test_unreadable_code(self) -> None:
        bad = Code()
        bad.op(10)
        bad.op(60)
        self.assertEqual(bad.kind(0), "unreadable")
        cut = Code()
        cut.op(64, 1)
        del cut.bytes[-1]
        self.assertEqual(cut.kind(0), "unreadable")
        open_end = Code()
        open_end.function(CREATE)
        del open_end.bytes[-1]
        self.assertEqual(open_end.kind(0), "unreadable")
        missing = Code()
        missing.op(61, 0x1000)
        missing.op(60)
        self.assertEqual(missing.kind(0), "unreadable")
        self.assertEqual(missing.kind(0xFFFFFFFE), "unreadable")


CXX = os.environ.get("CXX", "c++")


@unittest.skipUnless(shutil.which(CXX), "no C++ compiler for the probe")
class ProbeParity(unittest.TestCase):
    """C++ and Python agree on seeded random code images."""

    def test_random_images(self) -> None:
        rng = random.Random(107)
        with tempfile.TemporaryDirectory(prefix="ubc-generic-parity-") as work:
            work = Path(work)
            probe = work / "probe"
            subprocess.run(
                [
                    CXX,
                    "-std=c++17",
                    "-O1",
                    "-I",
                    str(ROOT / "include"),
                    str(ROOT / "tools/profile/generic_entry_probe.cpp"),
                    "-o",
                    str(probe),
                ],
                check=True,
            )
            roles = work / "roles"
            roles.write_text(
                "".join(
                    f"{i} {ge.ROLE_NUMBERS[ge.external_role(name)]}\n"
                    for i, name in enumerate(EXTERNAL_NAMES)
                    if ge.external_role(name) != "other"
                )
            )
            mismatches, kinds = [], set()
            for case in range(300):
                code = random_code(rng)
                dat = code_dat(code)
                queries = [
                    (rng.randint(0, len(code) + 2), rng.random() < 0.1)
                    for _ in range(6)
                ]
                queries.append((0, False))
                (work / "code").write_bytes(code)
                (work / "queries").write_text(
                    "".join(f"{s} {int(e)}\n" for s, e in queries)
                )
                lines = subprocess.run(
                    [str(probe), str(work / "code"), str(roles), str(work / "queries")],
                    check=True,
                    capture_output=True,
                    text=True,
                ).stdout.splitlines()
                for (start, end_text), line in zip(queries, lines, strict=True):
                    verdict = ge.classify(dat, start, end_text)
                    expected = " ".join(
                        [str(verdict["kind"])]
                        + [
                            str(int(verdict[k]))
                            for k in ("creates", "removes", "closes_station")
                        ]
                    )
                    kinds.add(expected.split()[0])
                    if line != expected:
                        mismatches.append(
                            f"case {case} start {start}: C++ {line} != {expected}"
                        )
            self.assertEqual(mismatches[:5], [])
            self.assertTrue(
                {"crafting", "navigation", "ending", "other", "unreadable"} <= kinds
            )


def random_code(rng: random.Random) -> bytes:
    code = bytearray()
    length = rng.randint(1, 120)
    while len(code) < length:
        r = rng.random()
        if r < 0.15:
            code.append(60)
        elif r < 0.30:
            target = rng.choice(
                [rng.randint(0, length + 10), rng.randint(0, 2**32 - 1)]
            )
            code.append(rng.choice([75, 76]))
            code += struct.pack("<I", target)
        elif r < 0.45:
            code.append(62)
            code += struct.pack("<I", rng.randint(0, 7))
        elif r < 0.60:
            code.append(61)
            code += struct.pack("<I", rng.randint(0, length + 5))
        elif r < 0.65:
            code.append(245)
            code += bytes(rng.randrange(256) for _ in range(5))
        elif r < 0.68:
            code.append(rng.randrange(256))
        else:
            opcode = rng.choice([64, 65, 9, 16, 70, 72])
            code.append(opcode)
            if opcode in (64, 65):
                code += struct.pack("<I", rng.randint(0, 9))
    if rng.random() < 0.3:
        code = code[: rng.randint(0, len(code))]
    return bytes(code)


if __name__ == "__main__":
    unittest.main()
