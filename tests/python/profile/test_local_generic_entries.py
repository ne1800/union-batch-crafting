"""Local parity of the generic-mode entry classifier on real scripts.

Skipped unless UBC_LOCAL_MARCELLO_DAT, UBC_LOCAL_DNDR_DAT, UBC_LOCAL_AHSSUN_DAT or
UBC_LOCAL_EDITION_DAT names a local reference GOTHIC.DAT. The scripts are only
read; the probe binary and its inputs live in a temporary directory.

For every production entry the C++ classifier
(include/ubc/engine/generic_entry.hpp, via tools/profile/generic_entry_probe.cpp)
must give the same verdict as the Python reference
(tools/profile/generic_entries.py). For the four reference scripts the number
of crafting entries outside blacklisted stations is pinned.
"""

from pathlib import Path
import os
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[3]
TOOLS = ROOT / "tools/profile"
sys.path.insert(0, str(TOOLS))
import generic_entries  # noqa: E402
from datfile import DatFile  # noqa: E402

CXX = os.environ.get("CXX", "c++")
CAMPAIGNS = {
    "marcello": "UBC_LOCAL_MARCELLO_DAT",
    "dndr": "UBC_LOCAL_DNDR_DAT",
    "edition": "UBC_LOCAL_EDITION_DAT",
    "ahssun": "UBC_LOCAL_AHSSUN_DAT",
}
# sha256 -> crafting entries outside blacklisted stations (study 0102).
REFERENCE_CRAFTING = {
    "b09e6df272f26e4d61a4b75c48a7873ecccee534aedcbbeae53d284534d7d060": 240,
    "71a7875aa24029ea6367c69d9f8c2d6e8c18a92aae002cc292bd92e5c907fbb4": 201,
    "b9e18ac81e08f9eac5942e23adff180f8ca239730eb4c4937b87a4f5bf7beda8": 73,
    "bd0a72ed6838ed752ee4cdbf7fa5e25ac78cddf44061a1b22c0dc6a6d1b0833c": 281,
}


def local_dats() -> dict[str, str]:
    return {
        name: os.environ[var] for name, var in CAMPAIGNS.items() if os.environ.get(var)
    }


@unittest.skipUnless(local_dats(), "no local reference GOTHIC.DAT configured")
class LocalGenericEntries(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.work = tempfile.TemporaryDirectory(prefix="ubc-generic-entries-")
        cls.probe = Path(cls.work.name) / "generic_entry_probe"
        subprocess.run(
            [
                CXX,
                "-std=c++17",
                "-O2",
                "-I",
                str(ROOT / "include"),
                str(TOOLS / "generic_entry_probe.cpp"),
                "-o",
                str(cls.probe),
            ],
            check=True,
        )

    @classmethod
    def tearDownClass(cls) -> None:
        cls.work.cleanup()

    def probe_verdicts(self, name: str, dat: DatFile, rows: list[dict]) -> list[str]:
        work = Path(self.work.name)
        code, roles, queries = (
            work / f"{name}.{ext}" for ext in ("code", "roles", "queries")
        )
        code.write_bytes(dat.code)
        roles.write_text(
            "".join(
                f"{symbol.index} {generic_entries.ROLE_NUMBERS[role]}\n"
                for symbol in dat.symbols
                if (role := generic_entries.external_role(symbol.name)) != "other"
            )
        )
        queries.write_text(
            "".join(f"{row['start']} {int(row['end_text'])}\n" for row in rows)
        )
        result = subprocess.run(
            [str(self.probe), str(code), str(roles), str(queries)],
            check=True,
            capture_output=True,
            text=True,
        )
        return result.stdout.splitlines()

    def test_cpp_matches_reference(self) -> None:
        for name, path in local_dats().items():
            with self.subTest(campaign=name):
                dat = DatFile.load(path)
                rows = generic_entries.evaluate(dat)
                self.assertTrue(rows, "no production entries found")
                self.assertTrue(all(row["start"] is not None for row in rows))
                lines = self.probe_verdicts(name, dat, rows)
                self.assertEqual(len(lines), len(rows))
                mismatches = []
                for row, line in zip(rows, lines):
                    expected = " ".join(
                        [str(row["kind"])]
                        + [
                            str(int(bool(row[k])))
                            for k in ("creates", "removes", "closes_station")
                        ]
                    )
                    if line != expected:
                        mismatches.append(
                            f"{row['name']}: C++ {line} != Python {expected}"
                        )
                self.assertEqual(mismatches, [])
                self.assertFalse(
                    [row["name"] for row in rows if row["kind"] == "unreadable"],
                    "reference entries must be readable",
                )
                expected_total = REFERENCE_CRAFTING.get(dat.sha256)
                if expected_total is not None:
                    summary = generic_entries.summary(dat, rows)
                    self.assertEqual(
                        summary["crafting_outside_blacklist"], expected_total
                    )
                    if name == "ahssun":
                        self.assertEqual(len(rows), 405)
                        for station, production, stays, closes in (
                            ("TISCHLER", 9, 9, 0),
                            ("SCHREIBPULT", 17, 44, 0),
                            ("POTIONALCHEMY", 4, 4, 38),
                            ("MAKERUNE", 3, 0, 37),
                            ("SMITHWEAPON", 1, 0, 17),
                            ("DRESSMAKER", 25, 0, 46),
                            ("TANFUR", 26, 0, 18),
                        ):
                            counts = summary["stations"]["MOBSI_" + station]
                            self.assertEqual(counts["production"], production)
                            self.assertEqual(counts.get("stays", 0), stays)
                            self.assertEqual(counts.get("closes_station", 0), closes)


if __name__ == "__main__":
    unittest.main()
