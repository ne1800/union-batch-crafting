"""Keep project hooks scoped to the index that owns the hook configuration."""

import os
from pathlib import Path
import subprocess
import tempfile
import unittest


HOOK = Path(__file__).resolve().parents[3] / "tools/lint/with-project-config.sh"


class ProjectHooks(unittest.TestCase):
    def test_shared_directory_with_two_indexes(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            subprocess.run(["git", "init", "-q", "--template="], cwd=root, check=True)
            config = root / ".pre-commit-config.yaml"
            config.touch()
            subprocess.run(["git", "add", config.name], cwd=root, check=True)
            command = ["bash", HOOK, "printf", "%s", "file with spaces.md"]
            self.assertEqual(
                subprocess.check_output(command, cwd=root), b"file with spaces.md"
            )
            other = dict(os.environ, GIT_INDEX_FILE=str(root / "other-index"))
            self.assertEqual(subprocess.check_output(command, cwd=root, env=other), b"")
