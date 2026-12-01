"""Statically check the x86 player callback slot using Clang's actual MS ABI layout."""

import json
from pathlib import Path
import re
import shlex
import subprocess
import sys
import tempfile


def main(database: Path) -> None:
    entry = next(
        row
        for row in json.loads(database.read_text())
        if "UnionBatchCraftingPlayer.dir" in Path(row["output"]).parts
        and Path(row["file"]).name == "native_selection_ui.cpp"
    )
    args = shlex.split(entry["command"])
    with tempfile.TemporaryDirectory() as tmp:
        # Reuse the player's compiler, target, definitions and include paths.
        # Keep the object and any compiler side files outside the player build.
        flags = [
            arg
            for arg in args[1:]
            if arg != "-c" and not arg.startswith(("/Fo", "/Fd"))
        ]
        layout = subprocess.check_output(
            [
                args[0],
                "-c",
                "-Xclang",
                "-fdump-vtable-layouts",
                "/Fo" + tmp + "/input.obj",
                *flags,
            ],
            cwd=entry["directory"],
            text=True,
        )
        table = layout.split("VFTable indices for 'ubc::NativeSelectionUi::Input' ", 1)
        if len(table) != 2:
            sys.exit("Missing player input vtable in the x86 compiler layout")
        entry_text = table[1].split("\n\n", 1)[0]
        slot = re.search(
            r"^\s*(\d+) \| int ubc::NativeSelectionUi::Input::handle\(int\)$",
            entry_text,
            re.MULTILINE,
        )
        if not slot:
            sys.exit("Missing Input::handle(int) in the player input vtable")
        # A compiler-generated virtual slot is not a C++17 constant expression.
        # Feed it back into the assertion next to the real handler declaration.
        subprocess.run(
            [args[0], "/Zs", f"/DUBC_COMPILER_INPUT_HANDLE_SLOT={slot[1]}", *flags],
            cwd=entry["directory"],
            check=True,
        )
        print(f"Player x86 ABI: Input::handle(int) occupies slot {slot[1]}")


if __name__ == "__main__":
    main(Path(sys.argv[1]))
