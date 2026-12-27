#!/usr/bin/env bash
# Checks the SARIF of tests/data/emitter.sarif, which the tests compare with what the emitter writes, against the official schema of
# SARIF 2.1.0. Needs Python with the package jsonschema, and the network.
#
#   scripts/check-sarif.sh [FILE...]

set -euo pipefail

cd "$(dirname "$0")/.."

schema=target/sarif/sarif-schema-2.1.0.json
if [[ ! -s $schema ]]; then
    mkdir -p "$(dirname "$schema")"
    curl -fsSL --retry 3 -o "$schema.part" https://docs.oasis-open.org/sarif/sarif/v2.1.0/errata01/os/schemas/sarif-schema-2.1.0.json
    mv "$schema.part" "$schema"
fi

(($# > 0)) || set -- tests/data/emitter.sarif
"${PYTHON:-python3}" - "$schema" "$@" <<'PYTHON'
import json
import sys

import jsonschema

with open(sys.argv[1], encoding="utf-8") as file:
    schema = json.load(file)
validator = jsonschema.validators.validator_for(schema)(schema)
failed = False
for name in sys.argv[2:]:
    with open(name, encoding="utf-8") as file:
        for error in validator.iter_errors(json.load(file)):
            failed = True
            print(f"{name}: {error.json_path}: {error.message}", file=sys.stderr)
sys.exit(failed)
PYTHON
echo "sarif: ok"
