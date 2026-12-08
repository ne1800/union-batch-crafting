"""Safeguards of the write-enabled helpers, using entirely our own test data."""

import contextlib
import io
import json
import os
from pathlib import Path
import shutil
import signal
import struct
import subprocess
import sys
import tempfile
import types
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[3]


def load_tool(name):
    path = ROOT / "tools" / name
    module = types.ModuleType(name)
    module.__file__ = str(path)
    # As with an actual CLI invocation, helpers can import adjacent modules without
    # relying on an incidental sys.path change from a previously loaded test suite.
    with patch.object(sys, "path", [str(path.parent), *sys.path]):
        exec(compile(path.read_text(), str(path), "exec"), module.__dict__)
    return module


class ToolTests(unittest.TestCase):
    def test_setup_dry_run_creates_nothing(self):
        tool = load_tool("build/setup-toolchain-WRITES.py")
        with tempfile.TemporaryDirectory(
            prefix="gothic-batch-test.", dir="/tmp"
        ) as directory:
            root = Path(directory)
            (root / ".git").mkdir()
            with (
                patch.object(tool, "ROOT", root),
                patch.object(sys, "argv", ["setup"]),
                contextlib.redirect_stdout(io.StringIO()),
            ):
                tool.main()
            self.assertEqual([".git"], sorted(p.name for p in root.iterdir()))

    def test_setup_rejects_unknown_archive_without_network(self):
        tool = load_tool("build/setup-toolchain-WRITES.py")
        with tempfile.TemporaryDirectory(
            prefix="gothic-batch-test.", dir="/tmp"
        ) as directory:
            root = Path(directory)
            (root / ".git").mkdir()
            (root / ".tools").mkdir()
            (root / ".tools" / tool.ARCHIVE_NAME).write_bytes(b"untrusted")
            with (
                patch.object(tool, "ROOT", root),
                patch.object(sys, "argv", ["setup", "--apply"]),
                patch.object(tool.urllib.request, "urlopen") as network,
            ):
                with self.assertRaises(SystemExit):
                    tool.main()
                network.assert_not_called()

    def test_setup_rejects_dangling_archive_symlink(self):
        tool = load_tool("build/setup-toolchain-WRITES.py")
        with tempfile.TemporaryDirectory(
            prefix="gothic-batch-test.", dir="/tmp"
        ) as directory:
            root = Path(directory)
            (root / ".git").mkdir()
            (root / ".tools").mkdir()
            (root / ".tools" / tool.ARCHIVE_NAME).symlink_to(root / "outside")
            with (
                patch.object(tool, "ROOT", root),
                patch.object(sys, "argv", ["setup", "--apply"]),
            ):
                with self.assertRaises(SystemExit):
                    tool.main()
            self.assertFalse((root / "outside").exists())

    def test_smoke_dry_run_never_starts_process(self):
        tool = load_tool("test/smoke-test-WRITES.py")
        with (
            patch.object(sys, "argv", ["smoke"]),
            patch.object(tool.subprocess, "run") as process,
            contextlib.redirect_stdout(io.StringIO()),
        ):
            tool.main()
            process.assert_not_called()

    def test_smoke_rejects_foreign_or_symlink_directory(self):
        tool = load_tool("test/smoke-test-WRITES.py")
        with self.assertRaises(RuntimeError):
            tool.validate_temporary(Path("/tmp"))
        with tempfile.TemporaryDirectory(
            prefix="gothic-batch-test.", dir="/tmp"
        ) as directory:
            root = Path(directory)
            tool.validate_temporary(root)
            link = root / "link"
            link.symlink_to(root, target_is_directory=True)
            with self.assertRaises(RuntimeError):
                tool.validate_temporary(link)

    def test_failed_wineserver_cleanup_preserves_prefix(self):
        tool = load_tool("test/smoke-test-WRITES.py")
        real_mkdtemp = tempfile.mkdtemp
        for failing_option in ("-k", "-w"):
            with (
                self.subTest(failing_option=failing_option),
                tempfile.TemporaryDirectory(
                    prefix="gothic-batch-test.", dir="/tmp"
                ) as directory,
            ):
                root = Path(directory)
                build = root / "build/windows"
                build.mkdir(parents=True)
                (build / "UnionBatchCraftingProbe.dll").write_bytes(b"own-fixture-dll")
                (build / "ubc_core_tests.exe").write_bytes(b"own-fixture-core")
                executable = bytearray(512)
                executable[:2] = b"MZ"
                struct.pack_into("<I", executable, 0x3C, 128)
                executable[128:132] = b"PE\0\0"
                struct.pack_into("<I", executable, 128 + 24 + 28, 0x400000)
                (build / "ubc_probe_host.exe").write_bytes(executable)
                created = []

                def create_directory(*args, **kwargs):
                    value = real_mkdtemp(*args, **kwargs)
                    created.append(Path(value))
                    return value

                def process(arguments, **kwargs):
                    environment = kwargs["env"]
                    self.assertEqual(
                        environment["WINEPREFIX"], str(created[0] / "prefix")
                    )
                    if arguments[0] == "/fake/wineserver":
                        return subprocess.CompletedProcess(
                            arguments, int(arguments[1] == failing_option)
                        )
                    if arguments[-1] == "1":
                        log = (
                            created[0]
                            / "Probe Ä mit Leerzeichen/UnionBatchCraftingProbe.log"
                        )
                        log.write_text(
                            "probe_version=1\ntarget_header_match=true\ngameplay_hooks=false\nscript_calls=false\n"
                        )
                    return subprocess.CompletedProcess(
                        arguments, 0, stdout="synthetic test"
                    )

                try:
                    with (
                        patch.object(tool, "ROOT", root),
                        patch.object(sys, "argv", ["smoke", "--apply"]),
                        patch.object(
                            tool.shutil,
                            "which",
                            side_effect=lambda name: "/fake/" + name,
                        ),
                        patch.object(
                            tool.tempfile, "mkdtemp", side_effect=create_directory
                        ),
                        patch.object(tool.subprocess, "run", side_effect=process),
                        contextlib.redirect_stdout(io.StringIO()),
                    ):
                        with self.assertRaisesRegex(
                            RuntimeError, "Wine-Aufräumen fehlgeschlagen"
                        ):
                            tool.main()
                    self.assertEqual(len(created), 1)
                    self.assertTrue(created[0].is_dir())
                    self.assertTrue((created[0] / "wine.log").is_file())
                finally:
                    for path in created:
                        tool.validate_temporary(path)
                        shutil.rmtree(path)

    def _prepare_smoke_fixtures(self, root: Path) -> None:
        build = root / "build/windows"
        build.mkdir(parents=True)
        (build / "UnionBatchCraftingProbe.dll").write_bytes(b"own-fixture-dll")
        (build / "ubc_core_tests.exe").write_bytes(b"own-fixture-core")
        executable = bytearray(512)
        executable[:2] = b"MZ"
        struct.pack_into("<I", executable, 0x3C, 128)
        executable[128:132] = b"PE\0\0"
        struct.pack_into("<I", executable, 128 + 24 + 28, 0x400000)
        (build / "ubc_probe_host.exe").write_bytes(executable)

    def test_smoke_failure_deletes_prefix_keeps_only_logs(self):
        tool = load_tool("test/smoke-test-WRITES.py")
        real_mkdtemp = tempfile.mkdtemp
        with tempfile.TemporaryDirectory(
            prefix="gothic-batch-test.", dir="/tmp"
        ) as directory:
            root = Path(directory)
            self._prepare_smoke_fixtures(root)
            created: list[Path] = []

            def create_directory(*args, **kwargs):
                value = real_mkdtemp(*args, **kwargs)
                created.append(Path(value))
                return value

            def process(arguments, **kwargs):
                if arguments[0] == "/fake/wineserver":
                    return subprocess.CompletedProcess(arguments, 0)
                prefix_dir = Path(kwargs["env"]["WINEPREFIX"])
                (prefix_dir / "drive_c").mkdir(parents=True, exist_ok=True)
                (prefix_dir / "drive_c/huge.bin").write_bytes(b"prefix-data")
                return subprocess.CompletedProcess(
                    arguments, 7, stdout="failing host output"
                )

            try:
                with (
                    patch.object(tool, "ROOT", root),
                    patch.object(sys, "argv", ["smoke", "--apply"]),
                    patch.object(
                        tool.shutil,
                        "which",
                        side_effect=lambda name: "/fake/" + name,
                    ),
                    patch.object(
                        tool.tempfile, "mkdtemp", side_effect=create_directory
                    ),
                    patch.object(tool.subprocess, "run", side_effect=process),
                    contextlib.redirect_stdout(io.StringIO()),
                ):
                    with self.assertRaisesRegex(RuntimeError, "fehlgeschlagen"):
                        tool.main()
                self.assertEqual(len(created), 1)
                work = created[0]
                self.assertTrue(work.is_dir())
                self.assertFalse((work / "prefix").exists())
                self.assertEqual(
                    sorted(p.name for p in work.iterdir()),
                    ["exitcodes.json", "hosts.log", "wine.log"],
                )
                codes = json.loads((work / "exitcodes.json").read_text())
                self.assertEqual(codes["status"], "FAIL")
                self.assertEqual(codes["runs"][0]["exit_code"], 7)
                self.assertFalse(codes["runs"][0]["timed_out"])
                self.assertIn("exit=7", (work / "hosts.log").read_text())
            finally:
                for path in created:
                    if path.exists():
                        tool.validate_temporary(path)
                        shutil.rmtree(path)

    def test_smoke_failure_with_keep_preserves_prefix(self):
        tool = load_tool("test/smoke-test-WRITES.py")
        real_mkdtemp = tempfile.mkdtemp
        with tempfile.TemporaryDirectory(
            prefix="gothic-batch-test.", dir="/tmp"
        ) as directory:
            root = Path(directory)
            self._prepare_smoke_fixtures(root)
            created: list[Path] = []

            def create_directory(*args, **kwargs):
                value = real_mkdtemp(*args, **kwargs)
                created.append(Path(value))
                return value

            def process(arguments, **kwargs):
                if arguments[0] == "/fake/wineserver":
                    return subprocess.CompletedProcess(arguments, 0)
                prefix_dir = Path(kwargs["env"]["WINEPREFIX"])
                (prefix_dir / "drive_c").mkdir(parents=True, exist_ok=True)
                (prefix_dir / "drive_c/keep.bin").write_bytes(b"kept")
                return subprocess.CompletedProcess(arguments, 3, stdout="fail")

            try:
                with (
                    patch.object(tool, "ROOT", root),
                    patch.object(sys, "argv", ["smoke", "--apply", "--keep"]),
                    patch.object(
                        tool.shutil,
                        "which",
                        side_effect=lambda name: "/fake/" + name,
                    ),
                    patch.object(
                        tool.tempfile, "mkdtemp", side_effect=create_directory
                    ),
                    patch.object(tool.subprocess, "run", side_effect=process),
                    contextlib.redirect_stdout(io.StringIO()),
                ):
                    with self.assertRaisesRegex(RuntimeError, "fehlgeschlagen"):
                        tool.main()
                work = created[0]
                self.assertTrue((work / "prefix/drive_c/keep.bin").is_file())
                self.assertTrue((work / "Probe Ä mit Leerzeichen").is_dir())
                self.assertTrue((work / "hosts.log").is_file())
                self.assertTrue((work / "wine.log").is_file())
                self.assertTrue((work / "exitcodes.json").is_file())
            finally:
                for path in created:
                    if path.exists():
                        tool.validate_temporary(path)
                        shutil.rmtree(path)

    def test_smoke_timeout_deletes_prefix_and_records_exitcode(self):
        tool = load_tool("test/smoke-test-WRITES.py")
        real_mkdtemp = tempfile.mkdtemp
        with tempfile.TemporaryDirectory(
            prefix="gothic-batch-test.", dir="/tmp"
        ) as directory:
            root = Path(directory)
            self._prepare_smoke_fixtures(root)
            created: list[Path] = []

            def create_directory(*args, **kwargs):
                value = real_mkdtemp(*args, **kwargs)
                created.append(Path(value))
                return value

            def process(arguments, **kwargs):
                if arguments[0] == "/fake/wineserver":
                    return subprocess.CompletedProcess(arguments, 0)
                prefix_dir = Path(kwargs["env"]["WINEPREFIX"])
                prefix_dir.mkdir(parents=True, exist_ok=True)
                raise subprocess.TimeoutExpired(arguments, 120, output="partial")

            try:
                with (
                    patch.object(tool, "ROOT", root),
                    patch.object(sys, "argv", ["smoke", "--apply"]),
                    patch.object(
                        tool.shutil,
                        "which",
                        side_effect=lambda name: "/fake/" + name,
                    ),
                    patch.object(
                        tool.tempfile, "mkdtemp", side_effect=create_directory
                    ),
                    patch.object(tool.subprocess, "run", side_effect=process),
                    contextlib.redirect_stdout(io.StringIO()),
                ):
                    with self.assertRaisesRegex(RuntimeError, "Zeitüberschreitung"):
                        tool.main()
                work = created[0]
                self.assertFalse((work / "prefix").exists())
                codes = json.loads((work / "exitcodes.json").read_text())
                self.assertEqual(codes["runs"][0]["exit_code"], 124)
                self.assertTrue(codes["runs"][0]["timed_out"])
                self.assertIn("exit=124 (timeout)", (work / "hosts.log").read_text())
            finally:
                for path in created:
                    if path.exists():
                        tool.validate_temporary(path)
                        shutil.rmtree(path)

    def test_report_timeout_removes_build_dir_keeps_logs_and_summary(self):
        tool = load_tool("test/test-report-WRITES.py")
        real_mkdtemp = tempfile.mkdtemp
        created: list[Path] = []
        build_present_at_tools: list[bool] = []

        def create_directory(*args, **kwargs):
            value = real_mkdtemp(*args, **kwargs)
            created.append(Path(value))
            return value

        def fake_run_step(name, _command, run_dir, _timeout):
            log = run_dir / f"{name}.log"
            if name == "configure":
                (run_dir / "native").mkdir(exist_ok=True)
                (run_dir / "native/artifact.o").write_bytes(b"obj")
                log.write_text("configured\n")
                return {
                    "name": name,
                    "status": "PASS",
                    "exit_code": 0,
                    "seconds": 0.1,
                    "log": str(log),
                }
            if name == "build":
                log.write_text("Timeout; eigene Testprozessgruppe beendet.\n")
                return {
                    "name": name,
                    "status": "TIMEOUT",
                    "exit_code": 124,
                    "seconds": 1.0,
                    "log": str(log),
                }
            build_present_at_tools.append((run_dir / "native").exists())
            log.write_text("Ran 5 tests in 0.1s\nOK\n")
            return {
                "name": name,
                "status": "PASS",
                "exit_code": 0,
                "seconds": 0.1,
                "log": str(log),
            }

        try:
            with (
                patch.object(tool.tempfile, "mkdtemp", side_effect=create_directory),
                patch.object(tool, "run_step", side_effect=fake_run_step),
                contextlib.redirect_stdout(io.StringIO()),
            ):
                rc = tool.main(["--apply", "--timeout-seconds", "1"])
            self.assertEqual(rc, 1)
            self.assertEqual(build_present_at_tools, [False])
            run_dir = created[0]
            self.assertFalse((run_dir / "native").exists())
            self.assertTrue((run_dir / "configure.log").is_file())
            self.assertTrue((run_dir / "build.log").is_file())
            self.assertTrue((run_dir / "tools.log").is_file())
            summary = json.loads((run_dir / "summary.json").read_text())
            self.assertEqual(summary["status"], "FAIL")
            self.assertEqual(summary["steps"][1]["status"], "TIMEOUT")
        finally:
            for path in created:
                if path.exists():
                    shutil.rmtree(path)

    def test_report_sigterm_removes_build_dir_keeps_logs_and_summary(self):
        tool = load_tool("test/test-report-WRITES.py")
        real_mkdtemp = tempfile.mkdtemp
        created: list[Path] = []

        def create_directory(*args, **kwargs):
            value = real_mkdtemp(*args, **kwargs)
            created.append(Path(value))
            return value

        def fake_run_step(name, _command, run_dir, _timeout):
            log = run_dir / f"{name}.log"
            if name == "configure":
                (run_dir / "native").mkdir(exist_ok=True)
                (run_dir / "native/artifact.o").write_bytes(b"obj")
                log.write_text("configured\n")
                return {
                    "name": name,
                    "status": "PASS",
                    "exit_code": 0,
                    "seconds": 0.1,
                    "log": str(log),
                }
            log.write_text("building...\n")
            os.kill(os.getpid(), signal.SIGTERM)
            raise AssertionError("SIGTERM handler should have interrupted run_step")

        try:
            with (
                patch.object(tool.tempfile, "mkdtemp", side_effect=create_directory),
                patch.object(tool, "run_step", side_effect=fake_run_step),
                contextlib.redirect_stdout(io.StringIO()),
            ):
                rc = tool.main(["--apply"])
            self.assertEqual(rc, 128 + signal.SIGTERM)
            run_dir = created[0]
            self.assertFalse((run_dir / "native").exists())
            self.assertTrue((run_dir / "configure.log").is_file())
            self.assertTrue((run_dir / "build.log").is_file())
            summary = json.loads((run_dir / "summary.json").read_text())
            self.assertEqual(summary["status"], "INTERRUPTED")
        finally:
            for path in created:
                if path.exists():
                    shutil.rmtree(path)

    def test_report_keyboard_interrupt_removes_build_dir_keeps_summary(self):
        tool = load_tool("test/test-report-WRITES.py")
        real_mkdtemp = tempfile.mkdtemp
        created: list[Path] = []

        def create_directory(*args, **kwargs):
            value = real_mkdtemp(*args, **kwargs)
            created.append(Path(value))
            return value

        def fake_run_step(name, _command, run_dir, _timeout):
            log = run_dir / f"{name}.log"
            if name == "configure":
                (run_dir / "native").mkdir(exist_ok=True)
                (run_dir / "native/artifact.o").write_bytes(b"obj")
                log.write_text("configured\n")
                return {
                    "name": name,
                    "status": "PASS",
                    "exit_code": 0,
                    "seconds": 0.1,
                    "log": str(log),
                }
            log.write_text("interrupted\n")
            raise KeyboardInterrupt

        try:
            with (
                patch.object(tool.tempfile, "mkdtemp", side_effect=create_directory),
                patch.object(tool, "run_step", side_effect=fake_run_step),
                contextlib.redirect_stdout(io.StringIO()),
            ):
                rc = tool.main(["--apply"])
            self.assertEqual(rc, 130)
            run_dir = created[0]
            self.assertFalse((run_dir / "native").exists())
            self.assertTrue((run_dir / "summary.json").is_file())
            self.assertTrue((run_dir / "build.log").is_file())
            summary = json.loads((run_dir / "summary.json").read_text())
            self.assertEqual(summary["status"], "INTERRUPTED")
        finally:
            for path in created:
                if path.exists():
                    shutil.rmtree(path)

    def test_report_run_step_real_timeout_stops_process_group(self):
        tool = load_tool("test/test-report-WRITES.py")
        with tempfile.TemporaryDirectory(
            prefix="gothic-batch-test.report-step-", dir="/tmp"
        ) as directory:
            run_dir = Path(directory)
            step = tool.run_step(
                "slow",
                [sys.executable, "-c", "import time; time.sleep(30)"],
                run_dir,
                0.2,
            )
            self.assertEqual(step["status"], "TIMEOUT")
            self.assertEqual(step["exit_code"], 124)
            self.assertIn("Timeout", Path(step["log"]).read_text())

    def test_report_cleanup_error_still_writes_summary(self):
        tool = load_tool("test/test-report-WRITES.py")
        real_mkdtemp = tempfile.mkdtemp
        created: list[Path] = []

        def create_directory(*args, **kwargs):
            value = real_mkdtemp(*args, **kwargs)
            created.append(Path(value))
            return value

        def fake_run_step(name, _command, run_dir, _timeout):
            log = run_dir / f"{name}.log"
            if name == "build":
                log.write_text("build failed\n")
                exit_code = 2
            else:
                log.write_text("Ran 5 tests in 0.1s\nOK\n")
                exit_code = 0
            return {
                "name": name,
                "status": "PASS" if exit_code == 0 else "FAIL",
                "exit_code": exit_code,
                "seconds": 0.1,
                "log": str(log),
            }

        def failing_remove(_build_dir, _run_dir):
            raise OSError(13, "Permission denied")

        err = io.StringIO()
        try:
            with (
                patch.object(tool.tempfile, "mkdtemp", side_effect=create_directory),
                patch.object(tool, "run_step", side_effect=fake_run_step),
                patch.object(tool, "remove_build_dir", side_effect=failing_remove),
                contextlib.redirect_stdout(io.StringIO()),
                contextlib.redirect_stderr(err),
            ):
                rc = tool.main(["--apply"])
            self.assertEqual(rc, 1)
            summary = json.loads((created[0] / "summary.json").read_text())
            self.assertEqual(summary["status"], "FAIL")
            self.assertEqual(
                summary["cleanup_errors"],
                ["PermissionError: [Errno 13] Permission denied"],
            )
            self.assertIn("native/ nicht entfernt", err.getvalue())
        finally:
            for path in created:
                if path.exists():
                    shutil.rmtree(path)

    def test_smoke_cleanup_error_keeps_original_failure(self):
        tool = load_tool("test/smoke-test-WRITES.py")
        real_mkdtemp = tempfile.mkdtemp
        with tempfile.TemporaryDirectory(
            prefix="gothic-batch-test.", dir="/tmp"
        ) as directory:
            root = Path(directory)
            self._prepare_smoke_fixtures(root)
            created: list[Path] = []

            def create_directory(*args, **kwargs):
                value = real_mkdtemp(*args, **kwargs)
                created.append(Path(value))
                return value

            def process(arguments, **kwargs):
                if arguments[0] == "/fake/wineserver":
                    return subprocess.CompletedProcess(arguments, 0)
                return subprocess.CompletedProcess(arguments, 7, stdout="failing")

            def failing_cleanup(_work):
                raise OSError(13, "Permission denied")

            err = io.StringIO()
            try:
                with (
                    patch.object(tool, "ROOT", root),
                    patch.object(sys, "argv", ["smoke", "--apply"]),
                    patch.object(
                        tool.shutil,
                        "which",
                        side_effect=lambda name: "/fake/" + name,
                    ),
                    patch.object(
                        tool.tempfile, "mkdtemp", side_effect=create_directory
                    ),
                    patch.object(tool.subprocess, "run", side_effect=process),
                    patch.object(
                        tool, "cleanup_failure_work", side_effect=failing_cleanup
                    ),
                    contextlib.redirect_stdout(io.StringIO()),
                    contextlib.redirect_stderr(err),
                ):
                    with self.assertRaisesRegex(RuntimeError, "fehlgeschlagen"):
                        tool.main()
                self.assertIn("nicht vollständig entfernt", err.getvalue())
            finally:
                for path in created:
                    if path.exists():
                        tool.validate_temporary(path)
                        shutil.rmtree(path)


if __name__ == "__main__":
    unittest.main()
