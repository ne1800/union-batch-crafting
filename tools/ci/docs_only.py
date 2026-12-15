"""Skip builds for documentation PRs or docs-only updates to a tested PR head."""

import json
import os
from pathlib import Path
import re
import subprocess


REQUIRED = {
    "checks (docs)",
    "checks (portable)",
    "checks (sanitizers)",
    "checks (windows)",
}
DOC = re.compile(
    rb"[^/]+\.md|docs/(?:[^/]+/)*[^/]+\.md|docs/images/[^/]+\.webp"
    rb"|packaging/workshop/[^/]+\.(?:md|txt|bbcode)"
)


def valid_sha(sha):
    return re.fullmatch("[0-9a-f]{40}", sha) is not None


def docs_diff(before, head):
    if before == head or not valid_sha(before) or not valid_sha(head):
        return False
    subprocess.run(["git", "merge-base", "--is-ancestor", before, head], check=True)
    # Deleting or renaming code into a docs path must still expose the old path.
    raw = subprocess.check_output(
        ["git", "diff", "--raw", "--no-renames", "-z", before, head, "--"]
    )
    fields = raw.split(b"\0")
    if not raw or fields.pop() or len(fields) % 2:
        return False
    for meta, path in zip(fields[::2], fields[1::2]):
        old, new, *_ = meta.split()
        if old not in (b":100644", b":000000") or new not in (b"100644", b"000000"):
            return False
        if not DOC.fullmatch(path):
            return False
    return True


def api(endpoint):
    repo = os.environ["GITHUB_REPOSITORY"]
    return json.loads(
        subprocess.check_output(
            ["gh", "api", f"repos/{repo}/actions/{endpoint}"], timeout=30
        )
    )


def tested(before):
    runs = api(f"workflows/ci.yml/runs?event=pull_request&head_sha={before}&per_page=1")
    run = runs["workflow_runs"][0]
    if (
        run["head_sha"] != before
        or run["event"] != "pull_request"
        or run["conclusion"] != "success"
    ):
        return False
    jobs = api(f"runs/{int(run['id'])}/jobs?filter=latest&per_page=100")
    required = [job for job in jobs["jobs"] if job["name"] in REQUIRED]
    return (
        len(required) == len(REQUIRED)
        and {job["name"] for job in required} == REQUIRED
        and all(
            job["head_sha"] == before and job["conclusion"] == "success"
            for job in required
        )
    )


def skip(event_name, event):
    try:
        if event_name != "pull_request" or event["action"] not in (
            "opened",
            "reopened",
            "synchronize",
        ):
            return False
        pr = event["pull_request"]
        base, head = pr["base"]["sha"], pr["head"]["sha"]
        if not valid_sha(base) or not valid_sha(head):
            return False
        # Ignore changes made on the base branch since the PR diverged.
        # Require a single merge base so an ambiguous diff never skips builds.
        (ancestor,) = subprocess.check_output(
            ["git", "merge-base", "--all", base, head],
            text=True,
            stderr=subprocess.PIPE,
        ).splitlines()
        if docs_diff(ancestor, head):
            return True
        if event["action"] != "synchronize":
            return False
        before = event["before"]
        return docs_diff(before, head) and tested(before)
    except (
        OSError,
        subprocess.SubprocessError,
        KeyError,
        IndexError,
        TypeError,
        ValueError,
    ) as error:
        print(f"Cannot verify PR changes ({type(error).__name__}), running all checks")
        return False


if __name__ == "__main__":
    event = json.loads(Path(os.environ["GITHUB_EVENT_PATH"]).read_text())
    docs = skip(os.environ["GITHUB_EVENT_NAME"], event)
    print("Documentation only, skipping builds" if docs else "Running all checks")
    with open(os.environ["GITHUB_OUTPUT"], "a") as output:
        print(f"docs={str(docs).lower()}", file=output)
