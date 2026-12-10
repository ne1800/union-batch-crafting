"""Portable checks of the generic-mode entry reference on a synthetic script."""

from pathlib import Path
import re
import struct
import sys
import unittest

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
    station = s.symbol("MOBSI_SMITHWEAPON", INT)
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


if __name__ == "__main__":
    unittest.main()
