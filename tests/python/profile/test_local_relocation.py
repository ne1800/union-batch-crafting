"""Local check of the generated script profiles against real scripts.

Skipped unless UBC_LOCAL_MARCELLO_DAT or UBC_LOCAL_DNDR_DAT names a local
reference GOTHIC.DAT; UBC_LOCAL_<CAMPAIGN>_SHIFTED_DAT may add a copy with
moved symbols and code. The scripts are only read. Parser images, binaries
and regenerated headers live in a temporary directory that is removed.

Coverage: everything a plugin verifier reads for a recipe (symbol slots,
code bytes, string texts) lies in the recipe group or its station share.
The only exemption are block verifiers (tobacco, DNdR alchemy and anvil):
they also hash the owner and choice functions of the other recipes of the
same route and station, which those recipes' groups check. Parity: when an
exact verifier rejects a recipe on a mutated script, the relocation rejects
it too, unless every mutated symbol is such an exemption of that recipe.
"""

from collections import defaultdict
from pathlib import Path
import hashlib
import json
import os
import struct
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[3]
TOOLS = ROOT / "tools/profile"
sys.path.insert(0, str(TOOLS))
import catalog_literals  # noqa: E402
import parser_image  # noqa: E402
import script_profile  # noqa: E402
from datfile import OP_PUSH_INT, STRING, SYMBOL_OPERANDS, DatFile  # noqa: E402

BLOCK_ROUTES = ("tobacco", "dndr")
BLOCK_ROLES = ("owner", "choice")

HEADERS = {
    "marcello": "marcello_204_fingerprints.hpp",
    "dndr": "dndr_26_fingerprints.hpp",
}
# Literals of the other campaign that match the reference by chance and are
# ignored: DNdR contract bindings in Marcello; Marcello bow, grind and flask
# bindings in DNdR.
FOREIGN_MATCHES = {"marcello": 11, "dndr": 44}
CXX = os.environ.get("CXX", "c++")


def compile_tool(source: str, output: Path, *flags: str) -> Path:
    subprocess.run(
        [
            CXX,
            "-std=c++17",
            "-O2",
            *flags,
            "-I",
            str(ROOT / "include"),
            str(TOOLS / source),
            "-o",
            str(output),
        ],
        check=True,
    )
    return output


class Campaign:
    def __init__(self, name: str, path: str, work: Path, recorder: Path, probe: Path):
        self.name, self.path, self.work, self.probe = name, path, work, probe
        self.recorder = recorder
        self.dat = DatFile.load(path)
        self.recipes = self.record(self.dat, "reference")
        literals = catalog_literals.scan(ROOT / "include")
        self.profile = script_profile.Builder(
            name, self.dat, self.recipes, literals
        ).build()

    def record(self, dat: DatFile, label: str) -> list[dict]:
        names = (
            parser_image.runtime_anonymous_names(dat, ROOT / "include")
            if self.name == "marcello"
            else {}
        )
        image = self.work / f"{self.name}-{label}-reads.img"
        recipes = parser_image.record(self.recorder, self.name, dat, image, names)
        outside = [hex(r["id"]) for r in recipes if r["outside"]]
        if outside:
            raise AssertionError(f"{label}: verifiers read outside the image {outside}")
        return recipes

    def exact_rejects(self, dat: DatFile, label: str) -> set[int]:
        """Recipes the plugin's exact verifiers reject on dat."""
        return {r["id"] for r in self.record(dat, label) if not r["matches"]}

    def exemptions(self) -> dict[int, set[int]]:
        owned: dict[tuple, set[int]] = defaultdict(set)
        for recipe in self.recipes:
            if script_profile.ROUTES[recipe["route"]] in BLOCK_ROUTES:
                owned[recipe["route"], recipe["station"]] |= {
                    index for role, index in recipe["own"] if role in BLOCK_ROLES
                }
        return {
            recipe["id"]: owned.get((recipe["route"], recipe["station"]), set())
            - {index for _, index in recipe["own"]}
            for recipe in self.recipes
        }

    def coverage_gaps(self) -> list[str]:
        """Verifier reads outside group and station share, per recipe."""
        dat, profile = self.dat, self.profile
        function_index = [record["index"] for record in profile.functions]
        data_index = [record["index"] for record in profile.data]
        texts = {
            text["reference_index"]: profile.functions[text["function"]]
            for text in profile.anonymous_texts
        }
        exemptions = self.exemptions()
        gaps = []
        for group, recipe in zip(profile.groups, self.recipes, strict=True):
            if group["recipe"] != recipe["id"]:
                return [f"group order differs at {recipe['id']:#x}"]
            share = profile.stations[group["station"]]
            functions = {
                function_index[k] for k in group["functions"] + share["functions"]
            }
            records = [profile.data[k] for k in group["data"] + share["data"]]
            data = {data_index[k] for k in group["data"] + share["data"]}
            checked = {record["index"] for record in records if record["text"]}
            exempt = exemptions[recipe["id"]]

            def bound_text(index: int) -> bool:
                carrier = texts.get(index)
                return (
                    carrier is not None
                    and carrier["index"] in functions
                    and not carrier["ignore_text"]
                )

            covered = script_profile.merged(
                dat.extent(dat.symbols[index]) for index in functions | exempt
            )
            label = f"{recipe['id']:#x}"
            for begin, end in recipe["code"]:
                if not any(a <= begin and end <= b for a, b in covered):
                    gaps.append(f"{label}: code {begin}..{end}")
            for slot in recipe["slots"]:
                symbol = dat.symbols[slot]
                if slot in functions | data | exempt:
                    continue
                if symbol.anonymous and bound_text(slot):
                    continue
                gaps.append(
                    f"{label}: slot {symbol.name if not symbol.anonymous else slot}"
                )
            for index in recipe["strings"]:
                symbol = dat.symbols[index]
                if bound_text(index) if symbol.anonymous else index in checked:
                    continue
                gaps.append(
                    f"{label}: text of {symbol.name if not symbol.anonymous else index}"
                )
        return gaps

    def relocate(self, dat: DatFile, label: str, player: bool = False) -> dict:
        image = self.work / f"{self.name}-{label}.img"
        parser_image.write(image, parser_image.build(dat))
        output = subprocess.run(
            [
                str(self.probe),
                self.name,
                str(image),
                "1" if player else "5",
                "player" if player else "scan",
            ],
            capture_output=True,
            text=True,
        ).stdout
        image.unlink()
        return json.loads(output)

    def recipe_ids(self, groups) -> set[int]:
        return {group["recipe"] for group in groups}

    def amount_mutation(self) -> tuple[DatFile, set[int], set[int]]:
        """Change one literal PUSH_INT in a function only one recipe uses."""
        profile = self.profile
        users: dict[int, set[int]] = {}
        for group in profile.groups:
            for record in group["functions"]:
                users.setdefault(record, set()).add(group["recipe"])
        shared = {r for station in profile.stations for r in station["functions"]}
        for group in profile.groups:
            for record_id in group["functions"]:
                record = profile.functions[record_id]
                if users[record_id] != {group["recipe"]} or record_id in shared:
                    continue
                start = record["start"]
                symbolic = {start + offset for offset in record["symbolic"]}
                for instruction in self.dat.instructions(
                    start, start + record["length"]
                ):
                    if (
                        instruction.opcode == OP_PUSH_INT
                        and instruction.offset not in symbolic
                        and 0 < instruction.operand < 1000
                    ):
                        code = bytearray(self.dat.code)
                        value = instruction.operand + 1
                        code[instruction.offset + 1 : instruction.offset + 5] = (
                            value.to_bytes(4, "little")
                        )
                        mutated = DatFile.parse(bytes(self._with_code(bytes(code))))
                        return mutated, {group["recipe"]}, {record["index"]}
        raise AssertionError("no recipe-owned literal found")

    def constant_mutation(self) -> tuple[DatFile, set[int], set[int]]:
        """Change one constant that only one station share binds."""
        profile = self.profile
        elsewhere: dict[int, set[int]] = {}
        for k, station in enumerate(profile.stations):
            for record in station["data"]:
                elsewhere.setdefault(record, set()).add(k)
        for group in profile.groups:
            for record in group["data"]:
                elsewhere.setdefault(record, set()).add(-1)
        for k, station in enumerate(profile.stations):
            members = [g for g in profile.groups if g["station"] == k]
            if len(members) < 2:
                continue
            for record_id in station["data"]:
                record = profile.data[record_id]
                if record["check_value"] and elsewhere[record_id] == {k}:
                    mutated = DatFile.parse(self.dat_bytes())
                    mutated.symbols[record["index"]].content = [record["value"] + 1]
                    return mutated, self.recipe_ids(members), {record["index"]}
        raise AssertionError("no station constant found")

    def call_amount_mutation(
        self, function: str, external: str, position: int
    ) -> tuple[DatFile, set[int]] | None:
        """Change the literal argument of an external call in one function."""
        if function not in self.dat.by_name:
            return None
        symbol = self.dat[function]
        start, end = self.dat.extent(symbol)
        code, slot_of = script_profile.consumers(self.dat, start, end)
        for k, instruction in enumerate(code):
            if (
                instruction.opcode == OP_PUSH_INT
                and slot_of.get(k) == ("external", external, position)
                and 0 < instruction.operand < 1000
            ):
                patched = bytearray(self.dat.code)
                patched[instruction.offset + 1 : instruction.offset + 5] = (
                    instruction.operand + 1
                ).to_bytes(4, "little")
                return DatFile.parse(self._with_code(bytes(patched))), {symbol.index}
        raise AssertionError(f"{function}: no literal {external} argument")

    def anonymous_text(self, instruction) -> bool:
        symbols = self.dat.symbols
        return (
            instruction.opcode in SYMBOL_OPERANDS
            and 0 <= instruction.operand < len(symbols)
            and symbols[instruction.operand].anonymous
            and symbols[instruction.operand].type == STRING
        )

    def text_user(self, consumer: str) -> tuple[int, int] | None:
        """First verifier-read profile function that hands an anonymous text
        to consumer (assigns it to that member or passes it to that external):
        (function index, code offset of the text operand)."""
        reads = script_profile.merged(
            span for recipe in self.recipes for span in recipe["code"]
        )
        for record in sorted(self.profile.functions, key=lambda r: r["start"]):
            start, end = record["start"], record["start"] + record["length"]
            if not any(a < end and start < b for a, b in reads):
                continue
            code = self.dat.instructions(start, end)
            for k, instruction in enumerate(code[:-1]):
                follower = code[k + 1]
                if (
                    self.anonymous_text(instruction)
                    and follower.opcode in SYMBOL_OPERANDS
                    and 0 <= follower.operand < len(self.dat.symbols)
                    and self.dat.symbols[follower.operand].name == consumer
                ):
                    return record["index"], instruction.offset
        return None

    def first_text(self, function: str) -> tuple[int, int] | None:
        if function not in self.dat.by_name:
            return None
        symbol = self.dat[function]
        start, end = self.dat.extent(symbol)
        for instruction in self.dat.instructions(start, end):
            if self.anonymous_text(instruction):
                return symbol.index, instruction.offset
        raise AssertionError(f"{function}: no anonymous text")

    def text_swap_mutation(
        self, place: tuple[int, int] | None
    ) -> tuple[DatFile, set[int]] | None:
        """Point one anonymous text operand to the next text with other content."""
        if place is None:
            return None
        function, offset = place
        symbols = self.dat.symbols
        old = symbols[int.from_bytes(self.dat.code[offset + 1 : offset + 5], "little")]
        new = next(
            s
            for s in symbols[old.index + 1 :]
            if s.anonymous
            and (s.type, s.flags, s.elements) == (old.type, old.flags, old.elements)
            and s.content != old.content
        )
        patched = bytearray(self.dat.code)
        patched[offset + 1 : offset + 5] = new.index.to_bytes(4, "little")
        return DatFile.parse(self._with_code(bytes(patched))), {function}

    def text_mutation(self, constant: str) -> tuple[DatFile, set[int]] | None:
        """Change the last byte of a named string constant."""
        if constant not in self.dat.by_name:
            return None
        mutated = DatFile.parse(self.dat_bytes())
        symbol = mutated[constant]
        text = symbol.content[0]
        symbol.content = [text[:-1] + (b"Y" if text.endswith(b"X") else b"X")]
        return mutated, {symbol.index}

    def dat_bytes(self) -> bytes:
        return Path(self.path).read_bytes()

    def _with_code(self, code: bytes) -> bytes:
        data = self.dat_bytes()
        return data[: len(data) - len(code)] + code


def initialized_alchemy(dat, *, cursor=True, damage=None):
    """Model the post-INIT_GLOBAL data in a disposable, non-executable image."""
    image = dict(parser_image.build(dat))
    symbols = bytearray(image[parser_image.SYMBOLS])

    def slot(name):
        return parser_image.STRIDE * dat[name].index + 0x18

    def assign(name, value):
        struct.pack_into("<I", symbols, slot(name), value)

    def number(name):
        return dat[name].content[0]

    talent = struct.unpack_from("<I", symbols, slot("PLAYER_TALENT_ALCHEMY"))[0]
    heap = bytearray(image[parser_image.HEAP])
    struct.pack_into("<I", heap, talent - parser_image.HEAP + 3 * 4, 1)
    image[parser_image.HEAP] = bytes(heap)
    if "ASMINT_INTERNALSTACK" in dat.by_name:
        base = 0x32000000
        handler = base + 0x2000
        # Derive the handler fixture from the local DAT. All targets refer
        # to synthetic symbol objects in the image. No native calls.
        data = bytearray(0x3000)

        def address(name):
            return parser_image.SYMBOLS + slot(name)

        move = number("ASMINT_OP_MOVMEMTOEAX")
        store = number("ASMINT_OP_MOVEAXTOMEM")
        struct.pack_into(
            "<BIHIHHIBIBHIBIBIB",
            data,
            handler - base,
            move,
            parser_image.PARSER + dat["ZCPARSER.STACK_STACKPTR"].offset,
            store,
            address("MEMINT_TOPPOPPOS"),
            number("ASMINT_OP_MOVESPTOEAX"),
            store,
            address("MEMINT_EXCEPTIONHANDLERESP"),
            move,
            address("MEMINT_SETUPEXCEPTIONHANDLER.HANDLEROFFSET"),
            number("ASMINT_OP_PUSHEAX"),
            number("ASMINT_OP_MOVMEMTOECX"),
            address("CONTENTPARSERADDRESS"),
            number("ASMINT_OP_CALL"),
            (number("MEMINT_SETUPEXCEPTIONHANDLER.ZCPARSER__DOSTACK_G2") - handler - 36)
            & 0xFFFFFFFF,
            number("ASMINT_OP_JMP"),
            (
                number("MEMINT_SETUPEXCEPTIONHANDLER.ZCPARSER__DOSTACK_SEH_G2")
                - handler
                - 41
            )
            & 0xFFFFFFFF,
            number("ASMINT_OP_RETN"),
        )
        assign(
            "MEMINT_SETUPEXCEPTIONHANDLER.HANDLEROFFSET",
            dat["MEMINT_EXCEPTIONHANDLER"].address,
        )
        assign("MEMINT_SETUPEXCEPTIONHANDLER.CALL", handler)
        assign("ASMINT_INTERNALSTACK", base)
        if cursor:
            assign("ASMINT_CURSOR", base + 0x1050)
            assign("ASMINT_LENGTH", number("ASM_STANDARDSTREAMLENGTH"))
        for i, name in enumerate(
            (
                "FINDKERNELDLLFUNCTION.KERNEL32DLL",
                "GETPROCADDRESS.CALL",
                "LOADLIBRARY.CALL",
                "VIRTUALPROTECT.ADR",
                "VIRTUALPROTECT.CALL",
            )
        ):
            assign(name, base + 0x1100 + i * 0x80)
        if damage == "handler":
            data[handler - base + 7] ^= 1
        elif damage == "constant":
            assign("ASMINT_INTERNALSTACKSIZE", 1023)
        elif damage == "stack":
            assign("ASMINT_INTERNALSTACK", 1)
        image[base] = bytes(data)
        image[0x791963] = struct.pack("<I", handler)
    image[parser_image.SYMBOLS] = bytes(symbols)
    return list(image.items())


@unittest.skipUnless(
    os.environ.get("UBC_LOCAL_MARCELLO_DAT") or os.environ.get("UBC_LOCAL_EDITION_DAT"),
    "set UBC_LOCAL_MARCELLO_DAT or UBC_LOCAL_EDITION_DAT",
)
class TolerantNeighborTest(unittest.TestCase):
    def test_healing_exclusion_and_changed_callback(self):
        with tempfile.TemporaryDirectory(prefix="ubc-neighbor-") as directory:
            work = Path(directory)
            recorder = compile_tool("record_catalog_reads.cpp", work / "recorder")
            probe = compile_tool(
                "relocation_probe.cpp", work / "probe", "-DUBC_GENERIC_DIAGNOSTIC"
            )
            player = compile_tool(
                "relocation_probe.cpp",
                work / "player",
                "-DUBC_PLAYER_RELEASE",
                "-DUBC_ENABLE_DNDR",
            )
            for name, env, callback, total in (
                ("marcello", "UBC_LOCAL_MARCELLO_DAT", "PC_ITPO_HEALTH_01_1", 98),
                ("edition-de", "UBC_LOCAL_EDITION_DAT", "PC_ITPO_HEALTH_01_INFO", 44),
            ):
                if not os.environ.get(env):
                    continue
                campaign = Campaign(name, os.environ[env], work, recorder, probe)
                changed, _ = campaign.call_amount_mutation(
                    callback, "CREATEINVITEMS", 2
                )
                for diagnostic, dat in ((True, campaign.dat), (False, changed)):
                    with self.subTest(campaign=name, diagnostic=diagnostic):
                        initial, late = work / "init.img", work / "world.img"
                        parser_image.write(initial, parser_image.build(dat))

                        def run(binary=probe, **options):
                            parser_image.write(
                                late, initialized_alchemy(dat, **options)
                            )
                            return json.loads(
                                subprocess.check_output(
                                    [binary, name, initial, "1", "player", late]
                                )
                            )

                        result = run()
                        print(name, result, file=sys.stderr)
                        self.assertEqual(result["diagnostic"], diagnostic)
                        self.assertEqual(result["active"], total - 1)
                        self.assertEqual(len(result["rejected"]), 1)
                        self.assertEqual(
                            result["rejected"][0]["reason"],
                            "not_evaluated" if diagnostic else "fingerprint_mismatch",
                        )
                        if not diagnostic:
                            actual = run(player)
                            self.assertTrue(actual["player_ok"], actual)
                            self.assertEqual(actual["strict"], result["strict"])
                            self.assertEqual(actual["active"], total - 1)
                        self.assertTrue(result["player_ok"], result)
                        self.assertTrue(result["routed"] and result["repeat"])
                        if name == "edition-de":
                            self.assertTrue(result["strict"])
                            continue
                        self.assertFalse(result["strict"])
                        self.assertEqual(
                            (
                                result["first"],
                                result["station"],
                                result["shared"],
                                result["symbol"],
                                result["expected"],
                                result["observed"],
                            ),
                            ("data.value", 1, 1, "ASMINT_CURSOR", 0, 0x32001050),
                        )
                        idle = run(cursor=False)
                        self.assertEqual(idle["symbol"], "ASMINT_INTERNALSTACK")
                        self.assertTrue(idle["player_ok"])
                        for damage, field in (
                            ("handler", "ikarus.handler"),
                            ("constant", "data.value"),
                            ("stack", "ikarus.stack_readable"),
                        ):
                            rejected = run(damage=damage)
                            self.assertEqual(rejected["failure"], field)
                            self.assertFalse(rejected["verified"], rejected)
                            self.assertFalse(rejected["player_ok"])


@unittest.skipUnless(
    os.environ.get("UBC_LOCAL_MARCELLO_DAT") or os.environ.get("UBC_LOCAL_DNDR_DAT"),
    "set UBC_LOCAL_MARCELLO_DAT or UBC_LOCAL_DNDR_DAT to a local reference script",
)
class LocalRelocationTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.directory = tempfile.TemporaryDirectory(prefix="ubc-profile-check-")
        cls.work = Path(cls.directory.name)
        cls.recorder = compile_tool("record_catalog_reads.cpp", cls.work / "recorder")
        cls.probe = compile_tool("relocation_probe.cpp", cls.work / "probe")

    @classmethod
    def tearDownClass(cls):
        cls.directory.cleanup()

    def campaigns(self):
        for name in HEADERS:
            path = os.environ.get(f"UBC_LOCAL_{name.upper()}_DAT")
            if path:
                with self.subTest(campaign=name):
                    yield Campaign(name, path, self.work, self.recorder, self.probe)

    def test_player_integration(self):
        for campaign in self.campaigns():
            total = len(campaign.recipes)
            if campaign.name == "marcello":
                # Golden output from the released exact verifier on all 98 recipes:
                # decisions, symbol slots, byte ranges and text payload references.
                trace = json.dumps(
                    campaign.recipes, sort_keys=True, separators=(",", ":")
                )
                self.assertEqual(
                    hashlib.sha256(trace.encode()).hexdigest(),
                    "a17d81edc03492a6094c3dfdc0671283fa32344047b947df5aac4f8e6c781552",
                )
            original = campaign.relocate(campaign.dat, "player-original", player=True)
            self.assertTrue(original["player_ok"], original)
            self.assertTrue(original["legacy_contracts"])
            self.assertEqual(original["checked"], total)
            self.assertEqual(original["callbacks"], original["all_callbacks"])
            self.assertEqual(original["programs"], 3)

            changed, rejected, _ = campaign.amount_mutation()
            if campaign.name == "marcello":
                changed, _ = campaign.call_amount_mutation(
                    "PC_FRYINGMEAT_ADDON_INFO", "CREATEINVITEMS", 2
                )
                rejected = {campaign.recipes[0]["id"]}
            mutant = campaign.relocate(changed, "player-amount", player=True)
            self.assertTrue(mutant["player_ok"], mutant)
            if campaign.name == "dndr":
                self.assertFalse(mutant["legacy_contracts"])
            self.assertEqual(campaign.recipe_ids(mutant["rejected"]), rejected)
            self.assertEqual(mutant["checked"], total - 1)
            shifted = os.environ.get(f"UBC_LOCAL_{campaign.name.upper()}_SHIFTED_DAT")
            if shifted:
                moved = campaign.relocate(
                    DatFile.load(shifted), "player-shift", player=True
                )
                self.assertTrue(moved["player_ok"], moved)
                if campaign.name == "dndr":
                    self.assertFalse(moved["legacy_contracts"])
                expected = total if campaign.name == "marcello" else 0
                self.assertEqual(moved["checked"], expected)
                self.assertEqual(
                    moved["callbacks"], original["callbacks"] if expected else 0
                )
                self.assertEqual(moved["programs"], 3 if expected else 0)
            print(
                f"{campaign.name} player: {original['checked']}/{total} recipes, "
                f"{original['callbacks']} callbacks, one amount change: {mutant['checked']}/{total}",
                file=sys.stderr,
            )

    def test_relocation(self):
        for campaign in self.campaigns():
            total = len(campaign.profile.groups)
            original = campaign.relocate(campaign.dat, "original")
            print(
                f"{campaign.name} original: {original['active']}/{original['total']} "
                f"identity={original['identity']} {original['ms']} ms",
                file=sys.stderr,
            )
            self.assertTrue(original["identity"])
            self.assertEqual(original["active"], total)
            self.assertLess(original["ms"], 250)
            shifted_path = os.environ.get(
                f"UBC_LOCAL_{campaign.name.upper()}_SHIFTED_DAT"
            )
            if shifted_path:
                shifted = campaign.relocate(DatFile.load(shifted_path), "shifted")
                print(
                    f"{campaign.name} shifted: {shifted['active']}/{shifted['total']} "
                    f"identity={shifted['identity']} {shifted['ms']} ms",
                    file=sys.stderr,
                )
                self.assertFalse(shifted["identity"])
                self.assertEqual(shifted["active"], total)
            for label, (dat, expected, mutated) in (
                ("amount", campaign.amount_mutation()),
                ("constant", campaign.constant_mutation()),
            ):
                result, rejected, _ = self.parity(campaign, dat, label, mutated)
                self.assertEqual(rejected, expected)
                self.assertEqual(
                    all(e["station"] for e in result["rejected"]), label == "constant"
                )

    def parity(self, campaign, dat, label, mutated):
        """Relocation rejects whatever the exact verifiers reject, except
        exempt block functions of other recipes (mutated symbols given)."""
        result = campaign.relocate(dat, label)
        rejected = {entry["recipe"] for entry in result["rejected"]}
        exact = campaign.exact_rejects(dat, label)
        print(
            f"{campaign.name} {label}: {result['active']}/{result['total']} rejected "
            f"{len(rejected)} via {sorted({e['record'] for e in result['rejected']})}, "
            f"exact verifiers reject {len(exact)}",
            file=sys.stderr,
        )
        self.assertTrue(result["valid"])
        exemptions = campaign.exemptions()
        missed = sorted(
            hex(r) for r in exact - rejected if not mutated <= exemptions[r]
        )
        self.assertEqual(missed, [], f"{label}: exact verifiers reject more")
        return result, rejected, exact

    def test_verifier_reads_are_covered(self):
        for campaign in self.campaigns():
            gaps = campaign.coverage_gaps()
            summary = campaign.profile.summary
            print(
                f"{campaign.name} coverage: {len(campaign.recipes)} recipes, "
                f"{len(gaps)} gaps, {summary['foreign_matches']} foreign literals "
                "ignored",
                file=sys.stderr,
            )
            self.assertEqual(gaps[:10], [])
            self.assertEqual(summary["foreign_matches"], FOREIGN_MATCHES[campaign.name])
            self.assertFalse(any(r["ignore_text"] for r in campaign.profile.functions))

    def test_review_mutations(self):
        tobacco = {
            "marcello": {0xB001, 0xB002, 0xB003},
            "dndr": {0x1B001, 0x1B002, 0x1B003},
        }
        for campaign in self.campaigns():
            cases = (
                (
                    "end_info_flasks",
                    campaign.call_amount_mutation(
                        "PC_POTIONALCHEMY_END_INFO", "CREATEINVITEMS", 2
                    ),
                ),
                ("name_value_text", campaign.text_mutation("NAME_VALUE")),
                ("tobacco_text", campaign.text_mutation("PRINT_TABAKSUCCESS")),
            )
            for label, case in cases:
                if case is None:
                    continue
                dat, mutated = case
                with self.subTest(campaign=campaign.name, mutation=label):
                    _, rejected, exact = self.parity(campaign, dat, label, mutated)
                    self.assertEqual(rejected, exact)
                    if label == "end_info_flasks" and campaign.name == "marcello":
                        self.assertLessEqual(tobacco["marcello"], rejected)
                    if label == "name_value_text" and campaign.name == "marcello":
                        self.assertEqual(rejected, set(range(0x9001, 0x9017)))
                    if label == "tobacco_text":
                        self.assertEqual(rejected, tobacco[campaign.name])

    def test_anonymous_text_swaps(self):
        """Every anonymous text operand of a profiled function is bound."""
        named = {"marcello": "PC_FRYINGMEAT_ADDON", "dndr": "PC_BOOZE_START"}
        consumers = ("C_ITEM.SCEMENAME", "C_ITEM.EFFECT", "C_ITEM.VISUAL")
        consumers += ("WLD_STOPEFFECT", "PRINT")
        for campaign in self.campaigns():
            cases = [(named[campaign.name], campaign.first_text(named[campaign.name]))]
            cases += [(c, campaign.text_user(c)) for c in consumers]
            swapped = 0
            for label, place in cases:
                case = campaign.text_swap_mutation(place)
                if case is None:
                    continue
                dat, mutated = case
                name = campaign.dat.symbols[place[0]].name
                with self.subTest(campaign=campaign.name, text=label, function=name):
                    _, rejected, exact = self.parity(
                        campaign, dat, f"text {label} in {name}", mutated
                    )
                    self.assertTrue(rejected)
                    if label == named[campaign.name]:
                        self.assertTrue(exact)
                        self.assertEqual(rejected, exact)
                swapped += 1
            self.assertGreaterEqual(swapped, 3)

    def test_generator_reproduces_header(self):
        for name in HEADERS:
            path = os.environ.get(f"UBC_LOCAL_{name.upper()}_DAT")
            if not path:
                continue
            with self.subTest(campaign=name):
                output = self.work / f"generated-{name}"
                for _ in range(2):
                    subprocess.run(
                        [
                            sys.executable,
                            "-B",
                            str(TOOLS / "generate-script-profile-WRITES.py"),
                            "--campaign",
                            name,
                            "--dat",
                            path,
                            "--recorder",
                            str(self.recorder),
                            "--output-dir",
                            str(output),
                            "--apply",
                        ],
                        check=True,
                        capture_output=True,
                    )
                committed = ROOT / "include/ubc/catalogs/generated" / HEADERS[name]
                self.assertEqual(
                    (output / HEADERS[name]).read_bytes(), committed.read_bytes()
                )


@unittest.skipUnless(
    os.environ.get("UBC_LOCAL_EDITION_DAT"), "set UBC_LOCAL_EDITION_DAT"
)
class EditionRelocationTest(unittest.TestCase):
    def test_quantity_contract_and_original_dialog(self):
        with tempfile.TemporaryDirectory(prefix="ubc-edition-check-") as directory:
            work = Path(directory)
            campaign = Campaign(
                "edition-de",
                os.environ["UBC_LOCAL_EDITION_DAT"],
                work,
                compile_tool("record_catalog_reads.cpp", work / "recorder"),
                compile_tool("relocation_probe.cpp", work / "probe"),
            )

            total = 44
            callbacks = 35

            def check(label, active):
                result = campaign.relocate(campaign.dat, label, player=True)
                self.assertTrue(result["player_ok"], result)
                self.assertEqual(
                    (
                        result["active"],
                        result["checked"],
                        result["callbacks"],
                        result["total"],
                    ),
                    (active, active, callbacks - (total - active), total),
                    result,
                )
                if active:
                    self.assertTrue(result["legacy_contracts"], result)

            check("reference", total)
            dat = campaign.dat
            for language in ("EN", "RU"):
                path = os.environ.get(f"UBC_LOCAL_EDITION_{language}_DAT")
                if path:
                    result = campaign.relocate(
                        DatFile.load(path), language, player=True
                    )
                    self.assertTrue(
                        result["player_ok"] and result["legacy_contracts"], result
                    )
                    self.assertEqual(
                        (
                            result["active"],
                            result["checked"],
                            result["callbacks"],
                            result["total"],
                        ),
                        (total, total, callbacks, total),
                    )
            for name, offsets in (
                ("PC_MAKEBOWS_ARROWS_X25_INFO", (1, 22, 59, 79, 99)),
                ("PC_MAKEBOWS_ARROWS_X100_INFO", (59,)),
                ("PC_ENCHANTING_DESTROYAMBER_INFO", (1, 37, 57)),
                ("PC_ENCHANTING_CREATEDIAMOND_INFO", (1, 37, 57)),
                ("PC_ORESMELTING_ADDON_INFO", (1, 37, 57)),
                ("PC_MAGICORESMELTING_ADDON_INFO", (1, 22, 59, 79, 99)),
            ):
                start, _ = dat.extent(dat[name])
                original = dat.code
                for offset in offsets:
                    changed = bytearray(original)
                    changed[start + offset] += 1
                    dat.code = bytes(changed)
                    check(f"work-{name}-{offset}", total - 1)
                dat.code = original
            start, end = dat.extent(dat["PC_MANA_START"])
            caption = next(
                dat.symbols[i.operand]
                for i in dat.instructions(start, end)
                if i.opcode in SYMBOL_OPERANDS and dat.symbols[i.operand].anonymous
            )
            caption.content = [b"Different label"]
            check("dialog-description", total)

            # Display texts in Edition workshop/tobacco INFO functions (EN/RU localization)
            # must stay active while functional strings like WLD_STOPEFFECT remain bound.
            for fn_name in (
                "PC_MAKEBOWS_ARROWS_X50_INFO",
                "PC_ENCHANTING_CREATEAMBER_INFO",
                "PC_ENCHANTING_DESTROYDIAMOND_INFO",
                "PC_ORESMELTING_ADDON_INFO",
                "PC_MAGICORESMELTING_ADDON_INFO",
                "PC_WOODSAW_ADDON_INFO",
                "PC_ITMI_TABAK_INFO",
                "PC_FRYINGMEAT_ADDON_INFO",
                "PC_LEATHERWORK_ADDON_INFO",
            ):
                fs, fe = dat.extent(dat[fn_name])
                anon = next(
                    dat.symbols[i.operand]
                    for i in dat.instructions(fs, fe)
                    if i.opcode in SYMBOL_OPERANDS and dat.symbols[i.operand].anonymous
                )
                anon.content = [b"Localized display text"]
            check("localized-display-texts", total)

            bs, be = dat.extent(dat["B_ENDPRODUCTIONDIALOG"])
            fx_sym = next(
                dat.symbols[i.operand]
                for i in dat.instructions(bs, be)
                if i.opcode in SYMBOL_OPERANDS and dat.symbols[i.operand].anonymous
            )
            orig_fx = fx_sym.content
            fx_sym.content = [b"CHANGED_FX"]
            mutated_fx = campaign.relocate(
                campaign.dat, "mutated-effect-name", player=True
            )
            self.assertTrue(mutated_fx["player_ok"], mutated_fx)
            self.assertEqual(
                (mutated_fx["active"], mutated_fx["callbacks"], mutated_fx["total"]),
                (0, 0, total),
                mutated_fx,
            )
            fx_sym.content = orig_fx
            check("restored-effect-name", total)

            herb, other = dat["ITPL_MANA_HERB_01"], dat["ITPL_MANA_HERB_02"]
            herb.name, other.name = other.name, herb.name
            start, end = dat.extent(dat["PC_ITPO_MANA_01_INFO"])
            operands = [
                i.offset + 1
                for i in dat.instructions(start, end)
                if i.opcode == OP_PUSH_INT and i.operand == herb.index
            ]
            self.assertEqual(len(operands), 2)
            code = bytearray(dat.code)
            for offset in operands:
                code[offset : offset + 4] = other.index.to_bytes(4, "little")
            # Mana extract uses the other herb. Its guard and debit move in the same permutation.
            start, end = dat.extent(dat["PC_ITPO_MANA_02_INFO"])
            extract = [
                i.offset + 1
                for i in dat.instructions(start, end)
                if i.opcode == OP_PUSH_INT and i.operand == other.index
            ]
            self.assertEqual(len(extract), 2)
            for offset in extract:
                code[offset : offset + 4] = herb.index.to_bytes(4, "little")
            dat.code = bytes(code)
            check("relocated-guard-and-debit", total)
            code[operands[0] : operands[0] + 4] = herb.index.to_bytes(4, "little")
            dat.code = bytes(code)
            check("different-guard-ingredient", total - 1)


@unittest.skipUnless(
    os.environ.get("UBC_LOCAL_EDITION_PL_DAT"), "set UBC_LOCAL_EDITION_PL_DAT"
)
class PolishEditionTest(unittest.TestCase):
    def test_polish_variants_and_rejections(self):
        with tempfile.TemporaryDirectory(prefix="ubc-edition-pl-") as directory:
            work = Path(directory)
            probe = compile_tool("relocation_probe.cpp", work / "probe")
            image = work / "pl.img"

            def check(dat, rejected=(), constructors=71):
                parser_image.write(image, parser_image.build(dat))
                result = json.loads(
                    subprocess.check_output([probe, "edition-pl", image, "1", "player"])
                )
                self.assertTrue(
                    result["player_ok"] and result["legacy_contracts"], result
                )
                self.assertFalse(result["identity"])
                self.assertEqual(result["total"], 33)
                self.assertEqual(result["constructors"], constructors)
                self.assertEqual(
                    {r["recipe"] for r in result["rejected"]}, set(rejected)
                )
                for key in ("active", "checked", "callbacks"):
                    self.assertEqual(result[key], 33 - len(rejected), result)

            for suffix in ("", "_OWW", "_WOA"):
                path = os.environ.get(f"UBC_LOCAL_EDITION_PL{suffix}_DAT")
                if not path:
                    continue
                with self.subTest(variant=suffix):
                    data = Path(path).read_bytes()
                    dat = DatFile.parse(data)
                    pins = (
                        ROOT / "include/ubc/catalogs/edition_alchemy_profile.hpp"
                    ).read_text()
                    self.assertIn(
                        f'{len(data)}, digest_literal("{hashlib.sha256(data).hexdigest()}")',
                        pins,
                    )
                    check(dat)
            dat = DatFile.load(os.environ["UBC_LOCAL_EDITION_PL_DAT"])
            original = dat.code
            for name, offset, rejected in (
                ("PC_ITPO_MANA_01_INFO", 1, [0x20004]),
                ("PC_ITPO_MANA_01_INFO", 117, [0x20004]),
                ("PC_COOKING_01_INFO", 1, [0x21003]),
                ("PC_ORESMELTING_ADDON_INFO", 37, [0x21004]),
                ("PC_MAGICORESMELTING_ADDON_INFO", 200, [0x21005]),
                ("PC_MAKEBOWS_ARROWS_X25_INFO", 59, [0x21200]),
                ("PC_ENCHANTING_CREATEAMBER_INFO", 37, [0x2120A]),
                ("B_USEENCHANTTABLE", 0, range(0x21203, 0x21211)),
            ):
                with self.subTest(function=name, offset=offset):
                    code = bytearray(original)
                    code[dat[name].address + offset] ^= 1
                    dat.code = bytes(code)
                    check(dat, rejected)
            dat.code = original
            code = bytearray(original)
            code[dat["ITPL_MANA_HERB_01"].address + 67] ^= 1
            dat.code = bytes(code)
            check(dat, constructors=70)
            dat.code = original
            dat["PLAYER_TALENT_BOWMAKE"].elements -= 1
            check(dat, range(0x21200, 0x21203))


if __name__ == "__main__":
    unittest.main()
