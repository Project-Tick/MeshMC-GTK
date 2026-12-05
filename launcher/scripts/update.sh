#!/bin/sh

# Add messages from the native launcher to the existing Crowdin template.
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
REPO=$(git -C "$ROOT" rev-parse --show-toplevel)
TEMPLATE=${TEMPLATE_FILE:-"$REPO/launcher/locale/template.pot"}
SOURCE_LIST=$(mktemp)
UPDATED=$(mktemp)
trap 'rm -f "$SOURCE_LIST" "$UPDATED"' EXIT

cd "$REPO"
cp "$TEMPLATE" "$UPDATED" || true
find launcher -type f \( -name '*.c' -o -name '*.h' \) | LC_ALL=C sort > "$SOURCE_LIST"
xgettext --language=C --from-code=UTF-8 --join-existing --sort-by-file \
    --keyword --keyword=mesh_tr:1 --keyword=mesh_tr_context:1c,2 --keyword=mesh_tr_context_noop:1c,2 \
    --keyword=mesh_tr_plural:1c,2,3 \
    --keyword=mesh_tr_format:1c,2 --files-from="$SOURCE_LIST" --output="$UPDATED"
cat "$UPDATED" > "$TEMPLATE"
