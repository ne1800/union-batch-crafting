#!/usr/bin/env python3
"""List or delete own /tmp/gothic-batch-test.* directories older than 24 hours.

Without --apply, only prints matching directories and their sizes.
Age filtering uses direct lstat(2) calls (never a shell function); any filter
error aborts immediately before deleting anything.
"""

from __future__ import annotations

import argparse
from collections.abc import Callable
from dataclasses import dataclass
import errno
import json
import math
import os
from pathlib import Path
import shutil
import stat
import sys
import time

TMP_ROOT = Path("/tmp")
PROC_ROOT = Path("/proc")
PREFIX = "gothic-batch-test."
DEFAULT_MIN_AGE_HOURS = 24.0


class FilterError(RuntimeError):
    """Raised when age, ownership, or process-usage filtering fails."""


@dataclass(frozen=True)
class CandidateDir:
    path: Path
    size_bytes: int
    age_seconds: float
    dev: int
    ino: int


@dataclass(frozen=True)
class ScanResult:
    tmp_root: Path
    min_age_hours: float
    eligible: list[CandidateDir]
    active: list[tuple[CandidateDir, list[str]]]


def positive_hours(value: str) -> float:
    try:
        hours = float(value)
    except ValueError as exc:
        raise argparse.ArgumentTypeError("Mindestalter muss eine Zahl sein") from exc
    if not math.isfinite(hours) or hours <= 0:
        raise argparse.ArgumentTypeError("Mindestalter muss groesser als 0 sein")
    return hours


def format_bytes(size: int) -> str:
    value = float(max(0, size))
    for unit in ("B", "KiB", "MiB", "GiB", "TiB"):
        if value < 1024.0 or unit == "TiB":
            if unit == "B":
                return f"{int(value)} B"
            return f"{value:.1f} {unit}"
        value /= 1024.0
    return f"{size} B"


def _validate_mtime(mtime: object, path: Path) -> float:
    if (
        isinstance(mtime, bool)
        or not isinstance(mtime, (int, float))
        or not math.isfinite(mtime)
        or mtime < 0
    ):
        raise FilterError(f"Invalid mtime {mtime!r} for {path}")
    return float(mtime)


def latest_mtime_and_size(
    directory: Path,
    *,
    stat_fn: Callable[[str | os.PathLike[str]], os.stat_result] = os.lstat,
) -> tuple[float, int]:
    """Return (newest_mtime, total_bytes) over directory without following symlinks.

    Any stat or scandir failure raises FilterError so callers fail closed.
    """
    try:
        top_st = stat_fn(directory)
    except Exception as exc:
        raise FilterError(f"stat failed for {directory}: {exc}") from exc
    if stat.S_ISLNK(top_st.st_mode) or not stat.S_ISDIR(top_st.st_mode):
        raise FilterError(f"Expected non-symlink directory: {directory}")

    latest = _validate_mtime(top_st.st_mtime, directory)
    top_dev = top_st.st_dev
    total_bytes = 0
    stack: list[Path] = [directory]
    while stack:
        current = stack.pop()
        try:
            with os.scandir(current) as entries:
                batch = list(entries)
        except Exception as exc:
            raise FilterError(f"Cannot inspect directory {current}: {exc}") from exc
        for entry in batch:
            entry_path = Path(entry.path)
            try:
                est = stat_fn(entry_path)
            except Exception as exc:
                raise FilterError(f"stat failed for {entry_path}: {exc}") from exc
            latest = max(latest, _validate_mtime(est.st_mtime, entry_path))
            if stat.S_ISDIR(est.st_mode):
                if est.st_dev != top_dev:
                    # rmtree would descend into a mounted filesystem; never delete across it.
                    raise FilterError(f"Mount point inside candidate: {entry_path}")
                stack.append(entry_path)
            else:
                total_bytes += max(0, int(est.st_size))
    return latest, total_bytes


def is_older_than(
    directory: Path,
    *,
    min_age_seconds: float,
    now: float,
    stat_fn: Callable[[str | os.PathLike[str]], os.stat_result] = os.lstat,
) -> tuple[bool, float, int]:
    """Evaluate the fail-closed lstat age filter for a candidate directory."""
    if not math.isfinite(min_age_seconds) or min_age_seconds <= 0:
        raise FilterError(f"Invalid min_age_seconds: {min_age_seconds!r}")
    if not math.isfinite(now) or now <= 0:
        raise FilterError(f"Invalid current timestamp: {now!r}")
    latest_mtime, total_bytes = latest_mtime_and_size(directory, stat_fn=stat_fn)
    age_seconds = now - latest_mtime
    return age_seconds > min_age_seconds, age_seconds, total_bytes


def _normalize_proc_target(target: str) -> str:
    if target.endswith(" (deleted)"):
        return target[: -len(" (deleted)")]
    return target


def _ignorable_proc_error(exc: OSError) -> bool:
    # EACCES/EPERM stay ignorable: same-uid desktop processes such as systemd --user or a
    # capability-holding compositor are routinely unreadable. Treating them as fatal would
    # abort every run; the 24 h age filter already excludes directories a live test writes to.
    return exc.errno in (
        errno.ENOENT,
        errno.ESRCH,
        errno.EACCES,
        errno.EPERM,
        errno.ENOTDIR,
        errno.EINVAL,
    )


def find_in_use_paths(
    candidates: list[Path],
    *,
    proc_root: Path = PROC_ROOT,
) -> dict[Path, list[str]]:
    """Return candidate directories referenced as cwd, open fd, exe, root, or mmap."""
    if not candidates:
        return {}
    if not proc_root.is_dir():
        raise FilterError(f"Proc filesystem unavailable: {proc_root}")
    if proc_root == PROC_ROOT:
        try:
            os.readlink(proc_root / str(os.getpid()) / "cwd")
        except OSError as exc:
            raise FilterError(f"Cannot read own /proc cwd: {exc}") from exc

    prefix_map: list[tuple[str, Path]] = []
    seen_prefixes: set[tuple[str, Path]] = set()
    for cand in candidates:
        for variant in (str(cand), str(cand.resolve())):
            key = (variant, cand)
            if key not in seen_prefixes:
                seen_prefixes.add(key)
                prefix_map.append(key)

    def match_candidate(raw_target: str) -> Path | None:
        target = _normalize_proc_target(raw_target)
        for prefix, cand in prefix_map:
            if target == prefix or target.startswith(prefix + "/"):
                return cand
        return None

    reasons: dict[Path, set[str]] = {}
    try:
        with os.scandir(proc_root) as proc_entries:
            pids = [entry for entry in proc_entries if entry.name.isdigit()]
    except OSError as exc:
        raise FilterError(f"Cannot scan {proc_root}: {exc}") from exc

    for entry in pids:
        pid = entry.name
        proc_dir = Path(entry.path)
        for probe in ("cwd", "exe", "root"):
            try:
                target = os.readlink(proc_dir / probe)
            except OSError as exc:
                if _ignorable_proc_error(exc):
                    continue
                raise FilterError(f"Failed reading {proc_dir / probe}: {exc}") from exc
            if hit := match_candidate(target):
                reasons.setdefault(hit, set()).add(f"pid {pid} ({probe})")

        fd_dir = proc_dir / "fd"
        try:
            with os.scandir(fd_dir) as fd_entries:
                fd_list = list(fd_entries)
        except OSError as exc:
            if not _ignorable_proc_error(exc):
                raise FilterError(f"Failed scanning {fd_dir}: {exc}") from exc
            fd_list = []
        for fd_entry in fd_list:
            try:
                target = os.readlink(fd_entry.path)
            except OSError as exc:
                if _ignorable_proc_error(exc):
                    continue
                raise FilterError(f"Failed reading {fd_entry.path}: {exc}") from exc
            if hit := match_candidate(target):
                reasons.setdefault(hit, set()).add(f"pid {pid} (fd {fd_entry.name})")

        maps_file = proc_dir / "maps"
        try:
            maps_text = maps_file.read_text(encoding="utf-8", errors="replace")
        except OSError as exc:
            if not _ignorable_proc_error(exc):
                raise FilterError(f"Failed reading {maps_file}: {exc}") from exc
            maps_text = ""
        for line in maps_text.splitlines():
            parts = line.split(None, 5)
            if len(parts) == 6 and parts[5].startswith("/"):
                if hit := match_candidate(parts[5].strip()):
                    reasons.setdefault(hit, set()).add(f"pid {pid} (maps)")

    return {path: sorted(tags) for path, tags in reasons.items()}


def scan_candidates(
    *,
    tmp_root: Path = TMP_ROOT,
    proc_root: Path = PROC_ROOT,
    min_age_hours: float = DEFAULT_MIN_AGE_HOURS,
    now: float | None = None,
    owner_uid: int | None = None,
    stat_fn: Callable[[str | os.PathLike[str]], os.stat_result] = os.lstat,
) -> ScanResult:
    """Discover and filter own /tmp/gothic-batch-test.* directories older than min_age_hours."""
    if not math.isfinite(min_age_hours) or min_age_hours <= 0:
        raise FilterError(f"Invalid min_age_hours: {min_age_hours!r}")
    if tmp_root.is_symlink() or not tmp_root.is_dir():
        raise FilterError(f"Invalid temporary root directory: {tmp_root}")

    uid = os.getuid() if owner_uid is None else owner_uid
    current_time = time.time() if now is None else now
    if not math.isfinite(current_time) or current_time <= 0:
        raise FilterError(f"Invalid current time: {current_time!r}")
    min_age_seconds = min_age_hours * 3600.0

    owned_dirs: list[tuple[Path, int, int]] = []
    try:
        with os.scandir(tmp_root) as entries:
            batch = sorted(entries, key=lambda e: e.name)
    except OSError as exc:
        raise FilterError(f"Cannot list {tmp_root}: {exc}") from exc

    for entry in batch:
        name = entry.name
        if not name.startswith(PREFIX) or name == PREFIX:
            continue
        path = tmp_root / name
        try:
            st = stat_fn(path)
        except FileNotFoundError:
            continue
        except Exception as exc:
            raise FilterError(f"stat failed for candidate {path}: {exc}") from exc
        if stat.S_ISLNK(st.st_mode) or not stat.S_ISDIR(st.st_mode):
            continue
        if st.st_uid != uid:
            continue
        owned_dirs.append((path, st.st_dev, st.st_ino))

    old_candidates: list[CandidateDir] = []
    for path, dev, ino in owned_dirs:
        is_old, age_seconds, size_bytes = is_older_than(
            path,
            min_age_seconds=min_age_seconds,
            now=current_time,
            stat_fn=stat_fn,
        )
        if is_old:
            old_candidates.append(
                CandidateDir(
                    path=path,
                    size_bytes=size_bytes,
                    age_seconds=age_seconds,
                    dev=dev,
                    ino=ino,
                )
            )

    in_use = find_in_use_paths(
        [item.path for item in old_candidates], proc_root=proc_root
    )
    eligible: list[CandidateDir] = []
    active: list[tuple[CandidateDir, list[str]]] = []
    for item in old_candidates:
        if item.path in in_use:
            active.append((item, in_use[item.path]))
        else:
            eligible.append(item)

    return ScanResult(
        tmp_root=tmp_root,
        min_age_hours=min_age_hours,
        eligible=eligible,
        active=active,
    )


def remove_tree_writable(root: str | os.PathLike[str]) -> None:
    """Delete root; on errors make the entry and its parent inside root writable, then retry.

    Read-only directories (for example copied payloads with mode 555) block unlink of
    their children, so the parent must become writable too. Nothing outside root is
    ever chmod-ed.
    """
    base = os.fspath(root)

    def retry(func, path: str, _exc: BaseException) -> None:
        for target in (os.path.dirname(path), path):
            inside = target == base or target.startswith(base + os.sep)
            if inside and not os.path.islink(target):
                os.chmod(target, stat.S_IRWXU)
        func(path)

    shutil.rmtree(base, onexc=retry)


def delete_candidates(
    scan: ScanResult,
    *,
    proc_root: Path = PROC_ROOT,
    owner_uid: int | None = None,
    stat_fn: Callable[[str | os.PathLike[str]], os.stat_result] = os.lstat,
) -> tuple[
    list[CandidateDir],
    list[tuple[CandidateDir, list[str]]],
    list[tuple[CandidateDir, str]],
]:
    """Re-verify ownership, identity, and process usage, then delete eligible directories.

    A delete error on one directory is recorded and does not stop the others; each
    was re-verified on its own.
    """
    uid = os.getuid() if owner_uid is None else owner_uid
    recheck_in_use = find_in_use_paths(
        [item.path for item in scan.eligible], proc_root=proc_root
    )
    removed: list[CandidateDir] = []
    newly_active: list[tuple[CandidateDir, list[str]]] = []
    failed: list[tuple[CandidateDir, str]] = []
    for item in scan.eligible:
        if item.path in recheck_in_use:
            newly_active.append((item, recheck_in_use[item.path]))
            continue
        if (
            item.path.parent != scan.tmp_root
            or not item.path.name.startswith(PREFIX)
            or item.path.name == PREFIX
        ):
            raise FilterError(f"Refusing unexpected path: {item.path}")
        try:
            cur = stat_fn(item.path)
        except Exception as exc:
            raise FilterError(f"Pre-delete stat failed for {item.path}: {exc}") from exc
        if (
            stat.S_ISLNK(cur.st_mode)
            or not stat.S_ISDIR(cur.st_mode)
            or cur.st_uid != uid
            or cur.st_dev != item.dev
            or cur.st_ino != item.ino
        ):
            raise FilterError(f"Candidate identity changed before delete: {item.path}")
        try:
            remove_tree_writable(item.path)
        except OSError as exc:
            failed.append((item, str(exc)))
            continue
        removed.append(item)
    return removed, newly_active, failed


def parse_args(argv: list[str] | None = None) -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--apply",
        action="store_true",
        help="Delete listed directories (without --apply only prints list and sizes)",
    )
    parser.add_argument(
        "--min-age-hours",
        type=positive_hours,
        default=DEFAULT_MIN_AGE_HOURS,
        help="Minimum directory age in hours (default 24)",
    )
    parser.add_argument(
        "--json",
        action="store_true",
        help="Output machine-readable JSON",
    )
    return parser.parse_args(argv)


def main(
    argv: list[str] | None = None,
    *,
    tmp_root: Path | None = None,
    proc_root: Path | None = None,
    now: float | None = None,
    owner_uid: int | None = None,
    stat_fn: Callable[[str | os.PathLike[str]], os.stat_result] = os.lstat,
) -> int:
    args = parse_args(argv)
    effective_tmp = TMP_ROOT if tmp_root is None else tmp_root
    effective_proc = PROC_ROOT if proc_root is None else proc_root
    try:
        scan = scan_candidates(
            tmp_root=effective_tmp,
            proc_root=effective_proc,
            min_age_hours=args.min_age_hours,
            now=now,
            owner_uid=owner_uid,
            stat_fn=stat_fn,
        )
        removed: list[CandidateDir] = []
        failed: list[tuple[CandidateDir, str]] = []
        active = list(scan.active)
        if args.apply:
            removed, newly_active, failed = delete_candidates(
                scan,
                proc_root=effective_proc,
                owner_uid=owner_uid,
                stat_fn=stat_fn,
            )
            active.extend(newly_active)
    except FilterError as exc:
        print(
            f"FEHLER: Filter fehlgeschlagen, nichts geloescht: {exc}", file=sys.stderr
        )
        return 1

    if args.json:
        payload = {
            "apply": args.apply,
            "tmp_root": str(scan.tmp_root),
            "min_age_hours": scan.min_age_hours,
            "eligible": [
                {
                    "path": str(item.path),
                    "size_bytes": item.size_bytes,
                    "age_hours": round(item.age_seconds / 3600.0, 2),
                }
                for item in scan.eligible
            ],
            "removed": [str(item.path) for item in removed],
            "failed": [
                {"path": str(item.path), "error": error} for item, error in failed
            ],
            "skipped_active": [
                {"path": str(item.path), "holders": holders} for item, holders in active
            ],
            "total_bytes": sum(
                item.size_bytes for item in (removed if args.apply else scan.eligible)
            ),
        }
        print(json.dumps(payload, indent=2))
        return 1 if failed else 0

    shown = removed if args.apply else scan.eligible
    total = sum(item.size_bytes for item in shown)
    if shown:
        for item in shown:
            hours = item.age_seconds / 3600.0
            print(f"{format_bytes(item.size_bytes):>10}  {hours:6.1f}h  {item.path}")
    else:
        print(
            f"Keine eigenen {effective_tmp / (PREFIX + '*')}-Ordner aelter als "
            f"{args.min_age_hours:g}h gefunden."
        )
    for item, holders in active:
        print(f"UEBERSPRUNGEN (in Benutzung: {', '.join(holders)}): {item.path}")
    for item, error in failed:
        print(f"FEHLER beim Loeschen: {item.path}: {error}", file=sys.stderr)
    if args.apply:
        print(f"Geloescht: {len(removed)} Ordner ({format_bytes(total)}).")
    else:
        print(
            f"Dry-run: {len(scan.eligible)} Ordner ({format_bytes(total)}). "
            "Mit --apply loeschen."
        )
    return 1 if failed else 0


if __name__ == "__main__":
    raise SystemExit(main())
