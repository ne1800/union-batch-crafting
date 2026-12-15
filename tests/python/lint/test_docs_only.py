"""Exercise the CI decision with real Git history and simulated Actions replies."""

import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools/ci"))
import docs_only

sys.path.pop(0)


class DocumentationPushTests(unittest.TestCase):
    def git(self, *args):
        return subprocess.check_output(["git", *args], text=True).strip()

    def commit(self, *paths):
        for name in paths:
            path = Path(name)
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text("changed")
        self.git("add", "-A")
        self.git("commit", "-qm", "test")
        return self.git("rev-parse", "HEAD")

    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.addCleanup(os.chdir, Path.cwd())
        os.chdir(tmp.name)
        self.git("init", "--template=")
        self.git("config", "user.name", "test")
        self.git("config", "user.email", "test@localhost")
        self.base = self.commit("initial.cpp")
        self.before = self.commit("main.cpp")
        self.head = self.commit(
            "README.md", "docs/guide.md", "packaging/workshop/en.bbcode"
        )
        self.event = {
            "action": "synchronize",
            "before": self.before,
            "pull_request": {"base": {"sha": self.base}, "head": {"sha": self.head}},
        }
        self.run_info = dict(
            id=42, head_sha=self.before, event="pull_request", conclusion="success"
        )
        self.jobs = [
            dict(name=f"checks ({name})", head_sha=self.before, conclusion="success")
            for name in ("portable", "sanitizers", "windows", "docs")
        ]

    def decision(self, event="pull_request", *, calls=0):
        with patch.object(
            docs_only,
            "api",
            side_effect=[{"workflow_runs": [self.run_info]}, {"jobs": self.jobs}],
        ) as api:
            result = docs_only.skip(event, self.event)
            self.assertEqual(api.call_count, calls)
            return result

    def test_docs_after_full_success(self):
        self.assertTrue(self.decision(calls=2))

    def test_each_required_job_must_have_passed(self):
        for job in self.jobs:
            with self.subTest(job=job["name"]), patch.dict(job, conclusion="skipped"):
                self.assertFalse(self.decision(calls=2))

    def test_docs_pr_from_merge_base_needs_no_previous_run(self):
        self.git("checkout", "--detach", "-q", self.before)
        self.event["pull_request"]["base"]["sha"] = self.commit("upstream.cpp")
        del self.event["before"]
        for action in ("opened", "reopened", "synchronize"):
            with self.subTest(action=action):
                self.event["action"] = action
                self.assertTrue(self.decision())
        self.event["before"] = self.before
        self.assertFalse(self.decision("push"))
        self.event["action"] = "edited"
        self.assertFalse(self.decision())

    def test_mixed_pr_needs_full_checks_on_open_and_reopen(self):
        for self.event["action"] in ("opened", "reopened"):
            self.assertFalse(self.decision())

    def test_missing_base_cannot_skip_even_after_success(self):
        for base in ({}, {"sha": "0" * 40}, {"sha": "HEAD"}):
            with self.subTest(base=base):
                self.event["pull_request"]["base"] = base
                self.assertFalse(self.decision())

    def test_docs_pr_mode_change(self):
        self.event["pull_request"]["base"]["sha"] = self.head
        Path("README.md").chmod(0o755)
        self.event["pull_request"]["head"]["sha"] = self.commit()
        self.assertFalse(self.decision())

    def test_force_push_with_docs_only_tree_difference(self):
        self.git("checkout", "--detach", "-q", self.before)
        self.event["before"] = self.commit("other.md")
        self.assertFalse(self.decision())

    def test_mixed_push(self):
        for path in (
            "VERSION",
            "tools/ci/dll.sha256",
            ".github/workflows/ci.yml",
            ".github/README.md",
            "CMakeLists.txt",
            "tests/test.cpp",
            "docs/setup.sh",
            "docs/build.cmake",
            "packaging/workshop/run.py",
        ):
            with self.subTest(path=path):
                self.event["before"] = self.git("rev-parse", "HEAD")
                self.event["pull_request"]["head"]["sha"] = self.commit(
                    path, path + ".md"
                )
                self.assertFalse(self.decision())

    def test_rename_cannot_hide_code(self):
        self.event["pull_request"]["base"]["sha"] = self.before
        Path("main.cpp").rename("file.md")
        self.event["pull_request"]["head"]["sha"] = self.commit()
        self.assertFalse(self.decision())

    def test_failed_or_incomplete_previous_run(self):
        self.run_info["conclusion"] = "failure"
        self.assertFalse(self.decision(calls=1))
        self.run_info["conclusion"] = "success"
        for conclusion in ("skipped", "failure", "cancelled", None):
            self.jobs[-1]["conclusion"] = conclusion
            self.assertFalse(self.decision(calls=2))
        self.jobs.pop()
        self.assertFalse(self.decision(calls=2))

    def test_wrong_head_or_missing_evidence(self):
        self.jobs[0]["head_sha"] = self.head
        self.assertFalse(self.decision(calls=2))
        for failure in (OSError(), IndexError(), ValueError(), KeyError()):
            with patch.object(docs_only, "api", side_effect=failure):
                self.assertFalse(docs_only.skip("pull_request", self.event))
