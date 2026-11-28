#!/bin/sh

# Publish UTF-8 PO catalogs and their content-addressed download index.
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
REPO=$(git -C "$ROOT" rev-parse --show-toplevel)
OUTPUT_DIR=${OUTPUT_DIR:-"$REPO/build-translations"}

exec python3 - "$REPO/launcher/locale" "$OUTPUT_DIR" <<'PY'
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

source, output = map(Path, sys.argv[1:])
output.mkdir(parents=True, exist_ok=True)
env = dict(os.environ, LC_ALL="C")
languages = {}


def publish(path, contents):
    with tempfile.NamedTemporaryFile(dir=output, delete=False) as temp:
        pending = Path(temp.name)
        try:
            temp.write(contents)
            temp.close()
            pending.chmod(0o644)
            pending.replace(path)
        finally:
            pending.unlink(missing_ok=True)


for catalog in sorted(source.glob("*.po")):
    report = subprocess.run(
        ["msgfmt", "--statistics", "--output-file", os.devnull, str(catalog)],
        check=True, text=True, stderr=subprocess.PIPE, env=env,
    ).stderr
    contents = catalog.read_bytes()
    contents.decode("utf-8")
    digest = hashlib.sha1(contents).hexdigest()
    name = f"{digest}.po"
    if not (output / name).exists():
        publish(output / name, contents)
    key = {"en": "en_GB", "pt": "pt_PT"}.get(catalog.stem, catalog.stem)
    stats = {group: int(count) for count, group in re.findall(r"(\d+) (translated|fuzzy|untranslated) ", report)}
    languages[key] = {
        "file": name,
        "sha1": digest,
        "size": len(contents),
        **{group: stats.get(group, 0) for group in ("translated", "fuzzy", "untranslated")},
    }

if not languages:
    sys.exit("No PO catalogs found")
index = {"file_type": "MMC-TRANSLATION-INDEX", "version": 3, "languages": languages}
publish(output / "index_v3.json", (json.dumps(index, ensure_ascii=False, indent=2) + "\n").encode("utf-8"))
PY
