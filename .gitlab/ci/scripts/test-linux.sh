#!/bin/sh

set -eu

build_dir=$1
shift

XDG_RUNTIME_DIR=$(mktemp -d)
export XDG_RUNTIME_DIR
trap 'rmdir "$XDG_RUNTIME_DIR" 2>/dev/null || true' EXIT

status=0
dbus-run-session -- meson test -C "$build_dir" --no-suite display --print-errorlogs "$@" || status=$?
GTK_A11Y=none GDK_BACKEND=x11 MESHMC_TEST_REQUIRE_DISPLAY=1 \
  dbus-run-session -- xvfb-run -a -s '-screen 0 1280x1024x24' \
  meson test -C "$build_dir" --suite display --logbase testlog-display --print-errorlogs "$@" || status=$?
exit "$status"
