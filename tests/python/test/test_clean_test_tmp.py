"""Unit tests for clean:test-tmp-WRITES (tools/test/clean-test-tmp-WRITES.py)."""

from __future__ import annotations

import contextlib
import importlib.util
import io
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time
import types
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[3]


def load_cleaner():
    path = ROOT / "tools/test/clean-test-tmp-WRITES.py"
    name = "ubc_clean_test_tmp"
    spec = importlib.util.spec_from_file_location(name, path)
    assert spec is not None and spec.loader is not None
    module = importlib.util.module_from_spec(spec)
    sys.modules[name] = module
    spec.loader.exec_module(module)
    return module


def set_tree_mtime(path: Path, timestamp: float) -> None:
    """Set mtime bottom-up so directories keep the requested timestamp."""
    if path.is_dir() and not path.is_symlink():
        for child in path.iterdir():
            set_tree_mtime(child, timestamp)
    os.utime(path, (timestamp, timestamp), follow_symlinks=False)


class CleanTestTmpTests(unittest.TestCase):
    def setUp(self) -> None:
        self.cleaner = load_cleaner()
        self.sandbox = Path(
            tempfile.mkdtemp(prefix="gothic-batch-test.clean-unit-", dir="/tmp")
        )
        self.tmp_root = self.sandbox / "fake_tmp"
        self.tmp_root.mkdir()
        self.addCleanup(self._cleanup_sandbox)

    def _cleanup_sandbox(self) -> None:
        if self.sandbox.exists():
            for root, dirs, files in os.walk(self.sandbox):
                os.chmod(root, 0o700)
                for name in dirs:
                    p = Path(root) / name
                    if not p.is_symlink():
                        os.chmod(p, 0o700)
                for name in files:
                    p = Path(root) / name
                    if not p.is_symlink():
                        os.chmod(p, 0o600)
            shutil.rmtree(self.sandbox)

    def _make_dir(self, name: str, *, payload: bytes, mtime: float) -> Path:
        target = self.tmp_root / name
        target.mkdir()
        (target / "data.bin").write_bytes(payload)
        set_tree_mtime(target, mtime)
        return target

    def test_dry_run_lists_old_dirs_and_sizes_without_deleting(self):
        now = 2_000_000.0
        old_dir = self._make_dir(
            "gothic-batch-test.old-1", payload=b"x" * 2048, mtime=now - 30 * 3600
        )
        new_dir = self._make_dir(
            "gothic-batch-test.new-1", payload=b"y" * 512, mtime=now - 2 * 3600
        )

        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            rc = self.cleaner.main(
                [],
                tmp_root=self.tmp_root,
                now=now,
            )
        self.assertEqual(rc, 0)
        text = out.getvalue()
        self.assertIn(str(old_dir), text)
        self.assertIn("2.0 KiB", text)
        self.assertIn("Dry-run:", text)
        self.assertNotIn(str(new_dir), text)
        self.assertTrue(old_dir.is_dir())
        self.assertTrue(new_dir.is_dir())

    def test_apply_deletes_only_old_own_non_symlink_dirs(self):
        now = 2_000_000.0
        old_time = now - 36 * 3600
        recent_time = now - 1 * 3600

        old_dir = self._make_dir(
            "gothic-batch-test.old-del", payload=b"a" * 4096, mtime=old_time
        )
        new_dir = self._make_dir(
            "gothic-batch-test.recent", payload=b"b" * 100, mtime=recent_time
        )
        # Top dir mtime is old, but contains a recently modified nested file.
        nested_fresh = self._make_dir(
            "gothic-batch-test.nested-fresh", payload=b"c" * 100, mtime=old_time
        )
        (nested_fresh / "sub").mkdir()
        (nested_fresh / "sub/live.log").write_bytes(b"fresh")
        os.utime(nested_fresh / "sub/live.log", (recent_time, recent_time))
        os.utime(nested_fresh / "sub", (old_time, old_time))
        os.utime(nested_fresh, (old_time, old_time))

        # Unrelated prefix, exact prefix without suffix, regular file, and symlink.
        unrelated = self._make_dir("other-dir", payload=b"d", mtime=old_time)
        exact_prefix = self._make_dir(
            "gothic-batch-test.", payload=b"e", mtime=old_time
        )
        regular_file = self.tmp_root / "gothic-batch-test.file"
        regular_file.write_bytes(b"file")
        os.utime(regular_file, (old_time, old_time))

        outside_target = self.sandbox / "outside-target"
        outside_target.mkdir()
        (outside_target / "secret.txt").write_text("keep")
        set_tree_mtime(outside_target, old_time)
        symlink_entry = self.tmp_root / "gothic-batch-test.symlink"
        symlink_entry.symlink_to(outside_target)
        os.utime(symlink_entry, (old_time, old_time), follow_symlinks=False)

        # Foreign-owned directory simulated by custom stat_fn.
        foreign_dir = self._make_dir(
            "gothic-batch-test.foreign", payload=b"f", mtime=old_time
        )
        real_lstat = os.lstat

        def fake_lstat(path):
            st = real_lstat(path)
            if Path(path) == foreign_dir:
                return os.stat_result(
                    (
                        st.st_mode,
                        st.st_ino,
                        st.st_dev,
                        st.st_nlink,
                        st.st_uid + 1,
                        st.st_gid,
                        st.st_size,
                        st.st_atime,
                        st.st_mtime,
                        st.st_ctime,
                    )
                )
            return st

        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            rc = self.cleaner.main(
                ["--apply", "--json"],
                tmp_root=self.tmp_root,
                now=now,
                stat_fn=fake_lstat,
            )
        self.assertEqual(rc, 0)
        payload = json.loads(out.getvalue())
        self.assertEqual(payload["removed"], [str(old_dir)])
        self.assertEqual(payload["total_bytes"], 4096)

        self.assertFalse(old_dir.exists())
        self.assertTrue(new_dir.is_dir())
        self.assertTrue(nested_fresh.is_dir())
        self.assertTrue(unrelated.is_dir())
        self.assertTrue(exact_prefix.is_dir())
        self.assertTrue(regular_file.is_file())
        self.assertTrue(symlink_entry.is_symlink())
        self.assertTrue((outside_target / "secret.txt").is_file())
        self.assertTrue(foreign_dir.is_dir())

    def test_skips_directory_used_as_process_cwd(self):
        now = time.time()
        old_time = now - 48 * 3600
        cwd_dir = self._make_dir(
            "gothic-batch-test.busy-cwd", payload=b"busy", mtime=old_time
        )
        idle_dir = self._make_dir(
            "gothic-batch-test.idle-cwd", payload=b"idle", mtime=old_time
        )

        with subprocess.Popen(
            [
                sys.executable,
                "-c",
                "import time; print('ready', flush=True); time.sleep(30)",
            ],
            cwd=cwd_dir,
            stdout=subprocess.PIPE,
            text=True,
        ) as proc:
            try:
                self.assertIsNotNone(proc.stdout)
                assert proc.stdout is not None
                self.assertEqual(proc.stdout.readline().strip(), "ready")
                out = io.StringIO()
                with contextlib.redirect_stdout(out):
                    rc = self.cleaner.main(
                        ["--apply", "--json"],
                        tmp_root=self.tmp_root,
                        now=now,
                    )
                self.assertEqual(rc, 0)
                payload = json.loads(out.getvalue())
                self.assertEqual(payload["removed"], [str(idle_dir)])
                self.assertEqual(
                    [item["path"] for item in payload["skipped_active"]],
                    [str(cwd_dir)],
                )
                self.assertTrue(cwd_dir.is_dir())
                self.assertFalse(idle_dir.exists())
            finally:
                proc.terminate()
                proc.wait(timeout=5)

    def test_skips_directory_with_open_file_in_running_process(self):
        now = time.time()
        old_time = now - 48 * 3600
        open_dir = self._make_dir(
            "gothic-batch-test.busy-fd", payload=b"open", mtime=old_time
        )
        idle_dir = self._make_dir(
            "gothic-batch-test.idle-fd", payload=b"idle", mtime=old_time
        )
        held_file = open_dir / "data.bin"

        with subprocess.Popen(
            [
                sys.executable,
                "-c",
                "import sys, time\n"
                "f = open(sys.argv[1], 'rb')\n"
                "print('ready', flush=True)\n"
                "time.sleep(30)\n",
                str(held_file),
            ],
            cwd="/tmp",
            stdout=subprocess.PIPE,
            text=True,
        ) as proc:
            try:
                self.assertIsNotNone(proc.stdout)
                assert proc.stdout is not None
                self.assertEqual(proc.stdout.readline().strip(), "ready")
                out = io.StringIO()
                with contextlib.redirect_stdout(out):
                    rc = self.cleaner.main(
                        ["--apply", "--json"],
                        tmp_root=self.tmp_root,
                        now=now,
                    )
                self.assertEqual(rc, 0)
                payload = json.loads(out.getvalue())
                self.assertEqual(payload["removed"], [str(idle_dir)])
                self.assertEqual(
                    [item["path"] for item in payload["skipped_active"]],
                    [str(open_dir)],
                )
                self.assertTrue(open_dir.is_dir())
                self.assertFalse(idle_dir.exists())
            finally:
                proc.terminate()
                proc.wait(timeout=5)

    def test_skips_deleted_fd_and_maps_entries_in_synthetic_proc(self):
        now = 2_000_000.0
        old_time = now - 48 * 3600
        deleted_fd_dir = self._make_dir(
            "gothic-batch-test.del-fd", payload=b"a", mtime=old_time
        )
        mapped_dir = self._make_dir(
            "gothic-batch-test.mapped", payload=b"b", mtime=old_time
        )
        sibling_dir = self._make_dir(
            "gothic-batch-test.mapped2", payload=b"c", mtime=old_time
        )

        fake_proc = self.sandbox / "proc"
        (fake_proc / "1234/fd").mkdir(parents=True)
        (fake_proc / "1234/cwd").symlink_to("/tmp")
        (fake_proc / "1234/fd/3").symlink_to(f"{deleted_fd_dir}/trace.log (deleted)")
        (fake_proc / "1234/maps").write_text(
            f"00400000-00401000 r-xp 00000000 00:01 1 {mapped_dir}/test.dll\n",
            encoding="utf-8",
        )

        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            rc = self.cleaner.main(
                ["--apply", "--json"],
                tmp_root=self.tmp_root,
                proc_root=fake_proc,
                now=now,
            )
        self.assertEqual(rc, 0)
        payload = json.loads(out.getvalue())
        self.assertEqual(payload["removed"], [str(sibling_dir)])
        self.assertEqual(
            sorted(item["path"] for item in payload["skipped_active"]),
            sorted([str(deleted_fd_dir), str(mapped_dir)]),
        )
        self.assertTrue(deleted_fd_dir.is_dir())
        self.assertTrue(mapped_dir.is_dir())
        self.assertFalse(sibling_dir.exists())

    def test_filter_error_on_stat_aborts_and_deletes_nothing(self):
        now = 2_000_000.0
        old_time = now - 48 * 3600
        first_old = self._make_dir(
            "gothic-batch-test.a-old", payload=b"first", mtime=old_time
        )
        second_broken = self._make_dir(
            "gothic-batch-test.b-broken", payload=b"second", mtime=old_time
        )
        real_lstat = os.lstat

        def failing_lstat(path):
            if Path(path) == second_broken / "data.bin":
                raise OSError("simulated stat failure")
            return real_lstat(path)

        err = io.StringIO()
        with contextlib.redirect_stderr(err):
            rc = self.cleaner.main(
                ["--apply"],
                tmp_root=self.tmp_root,
                now=now,
                stat_fn=failing_lstat,
            )
        self.assertEqual(rc, 1)
        self.assertIn("Filter fehlgeschlagen", err.getvalue())
        # Neither directory may be deleted when the age filter fails on any candidate.
        self.assertTrue(first_old.is_dir())
        self.assertTrue(second_broken.is_dir())

    def test_filter_error_on_invalid_mtime_aborts_and_deletes_nothing(self):
        now = 2_000_000.0
        old_time = now - 48 * 3600
        first_old = self._make_dir(
            "gothic-batch-test.a-valid", payload=b"ok", mtime=old_time
        )
        bad_mtime = self._make_dir(
            "gothic-batch-test.b-bad-mtime", payload=b"bad", mtime=old_time
        )
        real_lstat = os.lstat

        def nan_mtime_lstat(path):
            st = real_lstat(path)
            if Path(path) == bad_mtime / "data.bin":
                return types.SimpleNamespace(
                    st_mode=st.st_mode,
                    st_ino=st.st_ino,
                    st_dev=st.st_dev,
                    st_uid=st.st_uid,
                    st_size=st.st_size,
                    st_mtime=float("nan"),
                )
            return st

        err = io.StringIO()
        with contextlib.redirect_stderr(err):
            rc = self.cleaner.main(
                ["--apply"],
                tmp_root=self.tmp_root,
                now=now,
                stat_fn=nan_mtime_lstat,
            )
        self.assertEqual(rc, 1)
        self.assertIn("Filter fehlgeschlagen", err.getvalue())
        self.assertTrue(first_old.is_dir())
        self.assertTrue(bad_mtime.is_dir())

    def test_filter_error_on_unreadable_subdir_aborts_and_deletes_nothing(self):
        if os.geteuid() == 0:
            self.skipTest("Root ignores directory chmod 000")
        now = 2_000_000.0
        old_time = now - 48 * 3600
        first_old = self._make_dir(
            "gothic-batch-test.a-ok", payload=b"ok", mtime=old_time
        )
        locked = self._make_dir(
            "gothic-batch-test.b-locked", payload=b"locked", mtime=old_time
        )
        secret_sub = locked / "unreadable"
        secret_sub.mkdir()
        set_tree_mtime(locked, old_time)
        os.chmod(secret_sub, 0o000)
        try:
            err = io.StringIO()
            with contextlib.redirect_stderr(err):
                rc = self.cleaner.main(
                    ["--apply"],
                    tmp_root=self.tmp_root,
                    now=now,
                )
            self.assertEqual(rc, 1)
            self.assertIn("Filter fehlgeschlagen", err.getvalue())
            self.assertTrue(first_old.is_dir())
            self.assertTrue(locked.is_dir())
        finally:
            os.chmod(secret_sub, 0o700)

    def test_filter_error_on_missing_proc_aborts_and_deletes_nothing(self):
        now = 2_000_000.0
        old_time = now - 48 * 3600
        old_dir = self._make_dir(
            "gothic-batch-test.no-proc", payload=b"keep", mtime=old_time
        )
        err = io.StringIO()
        with contextlib.redirect_stderr(err):
            rc = self.cleaner.main(
                ["--apply"],
                tmp_root=self.tmp_root,
                proc_root=self.sandbox / "missing-proc",
                now=now,
            )
        self.assertEqual(rc, 1)
        self.assertIn("Filter fehlgeschlagen", err.getvalue())
        self.assertTrue(old_dir.is_dir())

    def test_mise_task_clean_dry_run(self):
        proc = subprocess.run(
            ["mise", "run", "-q", "clean:test-tmp-WRITES", "--", "--json"],
            cwd=ROOT,
            capture_output=True,
            text=True,
            check=True,
            timeout=15,
        )
        payload = json.loads(proc.stdout)
        self.assertFalse(payload["apply"])
        self.assertEqual(payload["tmp_root"], "/tmp")
        self.assertEqual(payload["min_age_hours"], 24.0)
        self.assertEqual(payload["removed"], [])

    def test_apply_deletes_old_dir_with_read_only_subdir(self):
        if os.geteuid() == 0:
            self.skipTest("Root ignores directory permissions")
        now = 2_000_000.0
        old_time = now - 48 * 3600
        target = self._make_dir(
            "gothic-batch-test.read-only", payload=b"ro", mtime=old_time
        )
        locked = target / "payload"
        locked.mkdir()
        (locked / "game.dll").write_bytes(b"dll")
        set_tree_mtime(target, old_time)
        os.chmod(locked / "game.dll", 0o444)
        os.chmod(locked, 0o555)

        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            rc = self.cleaner.main(
                ["--apply", "--json"], tmp_root=self.tmp_root, now=now
            )
        self.assertEqual(rc, 0)
        self.assertEqual(json.loads(out.getvalue())["removed"], [str(target)])
        self.assertFalse(target.exists())

    def test_mount_point_inside_candidate_aborts_and_deletes_nothing(self):
        now = 2_000_000.0
        old_time = now - 48 * 3600
        first_old = self._make_dir(
            "gothic-batch-test.a-plain", payload=b"ok", mtime=old_time
        )
        mounted = self._make_dir(
            "gothic-batch-test.b-mount", payload=b"m", mtime=old_time
        )
        (mounted / "mnt").mkdir()
        set_tree_mtime(mounted, old_time)
        real_lstat = os.lstat

        def other_device_lstat(path):
            st = real_lstat(path)
            if Path(path) == mounted / "mnt":
                return types.SimpleNamespace(
                    st_mode=st.st_mode,
                    st_ino=st.st_ino,
                    st_dev=st.st_dev + 1,
                    st_uid=st.st_uid,
                    st_size=st.st_size,
                    st_mtime=st.st_mtime,
                )
            return st

        err = io.StringIO()
        with contextlib.redirect_stderr(err):
            rc = self.cleaner.main(
                ["--apply"],
                tmp_root=self.tmp_root,
                now=now,
                stat_fn=other_device_lstat,
            )
        self.assertEqual(rc, 1)
        self.assertIn("Mount point", err.getvalue())
        self.assertTrue(first_old.is_dir())
        self.assertTrue((mounted / "mnt").is_dir())

    def test_delete_error_is_reported_and_other_dirs_still_removed(self):
        now = 2_000_000.0
        old_time = now - 48 * 3600
        failing = self._make_dir(
            "gothic-batch-test.a-fails", payload=b"x", mtime=old_time
        )
        removable = self._make_dir(
            "gothic-batch-test.b-ok", payload=b"y", mtime=old_time
        )
        real_remove = self.cleaner.remove_tree_writable

        def flaky_remove(root):
            if Path(root) == failing:
                raise PermissionError(13, "Permission denied", str(root))
            real_remove(root)

        out, err = io.StringIO(), io.StringIO()
        with (
            patch.object(
                self.cleaner, "remove_tree_writable", side_effect=flaky_remove
            ),
            contextlib.redirect_stdout(out),
            contextlib.redirect_stderr(err),
        ):
            rc = self.cleaner.main(["--apply"], tmp_root=self.tmp_root, now=now)
        self.assertEqual(rc, 1)
        self.assertIn(f"FEHLER beim Loeschen: {failing}", err.getvalue())
        self.assertIn("Geloescht: 1 Ordner", out.getvalue())
        self.assertTrue(failing.is_dir())
        self.assertFalse(removable.exists())


if __name__ == "__main__":
    unittest.main()
