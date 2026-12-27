#!/usr/bin/env bash
# Builds and runs consumer/, a project outside the package that depends on it, and compares what it prints.
#
#   scripts/check-consumer.sh             check
#   scripts/check-consumer.sh --update    write consumer/expected.txt

set -euo pipefail

cd "$(dirname "$0")/../consumer"

output=$(cx run -q | tr -d '\r') # Windows ends lines with \r\n
if [[ ${1:-} == --update ]]; then
    printf '%s\n' "$output" >expected.txt
else
    diff -u expected.txt <(printf '%s\n' "$output") || {
        echo "error: the consumer project prints something else" >&2
        exit 1
    }
fi
echo "consumer: ok"
