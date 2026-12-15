#!/usr/bin/env bash
# A working directory can be shared by independent Git indexes. Only check
# files from the index that owns this project's hook configuration.
set -euo pipefail
config=$(git ls-files -- .pre-commit-config.yaml)
if [[ -n "$config" ]]; then
  exec "$@"
fi
