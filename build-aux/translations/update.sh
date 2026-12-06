#!/bin/sh

# Regenerate the template using the same Gettext arguments as the build.
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
REPO=$(git -C "$ROOT" rev-parse --show-toplevel)
meson compile -C "${1:-"$REPO/build"}" meshmc-pot
if [ -n "${TEMPLATE_FILE:-}" ] && [ "$TEMPLATE_FILE" != "$REPO/po/meshmc.pot" ]; then
    cp "$REPO/po/meshmc.pot" "$TEMPLATE_FILE"
fi
