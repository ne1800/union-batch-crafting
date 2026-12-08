#!/usr/bin/env bash
#MISE description="List or delete own /tmp/gothic-batch-test.* directories older than 24h with --apply"
set -euo pipefail
exec python3 -B tools/test/clean-test-tmp-WRITES.py "$@"
