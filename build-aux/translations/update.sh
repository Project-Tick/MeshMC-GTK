#!/bin/sh

# Add messages from the native launcher to the existing Crowdin template.
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
REPO=$(git -C "$ROOT" rev-parse --show-toplevel)
TEMPLATE=${TEMPLATE_FILE:-"$REPO/po/meshmc.pot"}
UPDATED=$(mktemp)
trap 'rm -f "$UPDATED"' EXIT

cd "$REPO"
cp "$TEMPLATE" "$UPDATED" || true
xgettext --from-code=UTF-8 --join-existing --sort-by-file \
    --keyword --keyword=mesh_tr:1 --keyword=mesh_tr_context:1c,2 --keyword=mesh_tr_context_noop:1c,2 \
    --keyword=mesh_tr_plural:1c,2,3 \
    --keyword=mesh_tr_format:1c,2 --files-from=po/POTFILES --output="$UPDATED"
cat "$UPDATED" > "$TEMPLATE"
