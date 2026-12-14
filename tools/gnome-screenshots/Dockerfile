ARG FEDORA_IMAGE=fedora:45
FROM ${FEDORA_IMAGE}

RUN dnf -q -y --setopt=install_weak_deps=False install \
      gcc meson ninja-build git gettext itstool appstream desktop-file-utils \
      gtk4-devel libadwaita-devel libarchive-devel libxml2-devel json-glib-devel \
      libsoup3-devel libwebp-devel libepoxy-devel qrencode-devel java-25-openjdk-devel \
      xorg-x11-server-Xwayland xauth xdotool xprop ImageMagick \
      adwaita-sans-fonts adwaita-mono-fonts adwaita-icon-theme \
      dbus-daemon dconf gsettings-desktop-schemas xdg-utils at-spi2-core \
      python3-gobject gnome-shell mesa-dri-drivers \
    && dnf clean all

COPY <<'WINDOW_DRIVER_C' /opt/meshmc-capture/window-driver.c
#define _GNU_SOURCE
#include <adwaita.h>
#include <dlfcn.h>
#include <glib/gstdio.h>

static GtkWindow *
find_window (const char *title)
{
  GListModel *windows = gtk_window_get_toplevels ();
  for (guint i = 0; i < g_list_model_get_n_items (windows); ++i)
    {
      GtkWindow *window = g_list_model_get_item (windows, i);
      if (gtk_widget_get_mapped (GTK_WIDGET (window)) &&
          g_strcmp0 (gtk_window_get_title (window), title) == 0)
        return window;
      g_object_unref (window);
    }
  return NULL;
}

static gboolean
dispatch (gpointer data)
{
  const char *command = data;
  g_autofree char *line = NULL;
  if (!g_file_get_contents (command, &line, NULL, NULL))
    return G_SOURCE_CONTINUE;

  g_auto (GStrv) parts = g_strsplit (g_strstrip (line), "|", 3);
  gboolean success = FALSE;
  if (g_strv_length (parts) == 3)
    {
      g_autoptr (GtkWindow) window = find_window (parts[1]);
      if (window && g_str_equal (parts[0], "close"))
        {
          gtk_window_close (window);
          success = TRUE;
        }
      else if (window && g_str_equal (parts[0], "prepare"))
        {
          GtkWidget *widget = GTK_WIDGET (window);
          g_object_set_data_full (G_OBJECT (window), "test-paintable", gtk_widget_paintable_new (widget), g_object_unref);
          gtk_window_present (window);
          gtk_widget_queue_draw (widget);
          success = TRUE;
        }
      else if (G_IS_ACTION_GROUP (window) && g_str_equal (parts[0], "action") &&
               g_action_group_get_action_enabled (G_ACTION_GROUP (window), parts[2]))
        {
          g_action_group_activate_action (G_ACTION_GROUP (window), parts[2], NULL);
          success = TRUE;
        }
      else if (window && g_str_equal (parts[0], "snapshot"))
        {
          GtkWidgetPaintable *paintable = g_object_get_data (G_OBJECT (window), "test-paintable");
          GtkWidget *widget = paintable ? gtk_widget_paintable_get_widget (paintable) : NULL;
          if (widget && gtk_widget_get_mapped (widget))
            {
              int width = gtk_widget_get_width (widget);
              int height = gtk_widget_get_height (widget);
              GtkSnapshot *snapshot = gtk_snapshot_new ();
              gdk_paintable_snapshot (GDK_PAINTABLE (paintable), snapshot, width, height);
              g_autoptr (GskRenderNode) node = gtk_snapshot_free_to_node (snapshot);
              if (node)
                {
                  graphene_rect_t region = GRAPHENE_RECT_INIT (0, 0, width, height);
                  GskRenderer *renderer = gtk_native_get_renderer (GTK_NATIVE (window));
                  g_autoptr (GdkTexture) texture = gsk_renderer_render_texture (renderer, node, &region);
                  success = gdk_texture_save_to_png (texture, parts[2]);
                }
            }
        }
    }
  g_autofree char *result = g_strconcat (command, ".result", NULL);
  g_file_set_contents (result, success ? "ok" : "missing", -1, NULL);
  g_unlink (command);
  return G_SOURCE_CONTINUE;
}

int
g_application_run (GApplication *application, int argc, char **argv)
{
  int (*real_run) (GApplication *, int, char **) = dlsym (RTLD_NEXT, "g_application_run");
  const char *command = g_getenv ("MESHMC_SHOT_COMMAND");
  if (command && GTK_IS_APPLICATION (application))
    {
      g_timeout_add (100, dispatch, (gpointer) command);
    }
  return real_run (application, argc, argv);
}
WINDOW_DRIVER_C

COPY <<'FIXTURE_PY' /opt/meshmc-capture/fixture.py
import gzip
import json
import struct
import sys
import zipfile
from pathlib import Path

profile = Path(sys.argv[1]) / "instances" / "survival"
game = profile / ".minecraft"
game.mkdir(exist_ok=True)
(profile / "notes.txt").write_text("Survival world with separate test instances for building and redstone.\n")

def nbt_string(value):
    raw = value.encode()
    return struct.pack(">H", len(raw)) + raw

for index, title in enumerate(["Birch Valley", "Copper Coast", "Mountain Workshop"], start=1):
    folder = game / "saves" / title
    folder.mkdir(parents=True)
    level = b"\x0a\x00\x00" + b"\x0a" + nbt_string("Data")
    level += b"\x08" + nbt_string("LevelName") + nbt_string(title)
    level += b"\x03" + nbt_string("GameType") + struct.pack(">i", 0)
    level += b"\x04" + nbt_string("LastPlayed") + struct.pack(">q", 1764604800000)
    level += b"\x04" + nbt_string("DayTime") + struct.pack(">q", index * 840000)
    level += b"\x00\x00"
    (folder / "level.dat").write_bytes(gzip.compress(level))

mods = game / "mods"
mods.mkdir()
for mod_id, name, version, description in [
    ("map_notes", "Map Notes", "1.2.0", "Keep notes about places in your world."),
    ("inventory_labels", "Inventory Labels", "2.4.1", "Add names to inventory groups."),
    ("build_palette", "Build Palette", "1.0.3", "Save a palette of building materials."),
]:
    metadata = {"schemaVersion": 1, "id": mod_id, "name": name, "version": version,
                "description": description, "authors": ["Example"], "environment": "client"}
    with zipfile.ZipFile(mods / f"{mod_id}-{version}.jar", "w") as archive:
        archive.writestr("fabric.mod.json", json.dumps(metadata))

pack = {"formatVersion": 1, "game": "minecraft", "versionId": "1.0.0",
        "name": "Birch Valley", "summary": "A small survival modpack",
        "files": [], "dependencies": {"minecraft": "1.21.11"}}
with zipfile.ZipFile(Path(sys.argv[1]) / "Birch Valley.mrpack", "w") as archive:
    archive.writestr("modrinth.index.json", json.dumps(pack))

accounts = [
    {"type": "MSA", "active": True, "xrp-main": {"extra": {"xid": "100"}},
     "profile": {"id": "0123456789abcdef0123456789abcdef", "name": "BirchBuilder"}},
    {"type": "MSA", "xrp-main": {"extra": {"xid": "200"}},
     "profile": {"id": "fedcba9876543210fedcba9876543210", "name": "CopperExplorer"}},
]
(Path(sys.argv[1]) / "accounts.json").write_text(json.dumps({"formatVersion": 3, "accounts": accounts}))
FIXTURE_PY

COPY <<'SESSION_SH' /opt/meshmc-capture/session.sh
#!/bin/bash
set -euo pipefail
export XDG_SESSION_TYPE=wayland XDG_CURRENT_DESKTOP=GNOME LIBGL_ALWAYS_SOFTWARE=1
export XDG_RUNTIME_DIR
XDG_RUNTIME_DIR=$(mktemp -d)
log="/results/gnome-$2-$3.log"
gnome-shell --headless --wayland --virtual-monitor 1280x840 > "$log" 2>&1 &
shell_pid=$!
trap 'kill "$shell_pid" 2>/dev/null || true' EXIT
for attempt in {1..30}; do
  if ! kill -0 "$shell_pid" 2>/dev/null; then
    tail -24 "$log"
    exit 1
  fi
  DISPLAY=$(sed -n 's/.*Using public X11 display \(:[0-9]*\),.*/\1/p' "$log" | tail -1)
  if [[ -n "$DISPLAY" ]]; then
    export DISPLAY GDK_BACKEND=x11
    auth=$(find "$XDG_RUNTIME_DIR" -maxdepth 1 -name '*Xwaylandauth*' -print -quit)
    if [[ -n "$auth" ]]; then export XAUTHORITY="$auth"; fi
    if timeout 2 xdotool getdisplaygeometry >/dev/null 2>&1; then
      sleep 2
      bash /opt/meshmc-capture/capture.sh "$@"
      exit $?
    fi
  fi
  sleep 1
done
tail -24 "$log"
exit 1
SESSION_SH

COPY <<'CAPTURE_SH' /opt/meshmc-capture/capture.sh
#!/bin/bash
set -euo pipefail
build_dir=$1
theme=$2
stage=$3
export LANG=C.UTF-8 LC_ALL=C.UTF-8 GSK_RENDERER=cairo GLYCIN_DISABLE_SANDBOX=i-know-the-risks
export ADW_DEBUG_COLOR_SCHEME="prefer-$theme"
export XDG_CURRENT_DESKTOP=GNOME
export XDG_DATA_HOME XDG_CONFIG_HOME
XDG_DATA_HOME=$(mktemp -d)
XDG_CONFIG_HOME=$(mktemp -d)
mkdir -p "$XDG_CONFIG_HOME/gtk-4.0"
printf '%s\n' '[Settings]' 'gtk-decoration-layout=:close' 'gtk-font-name=Adwaita Sans 11' 'gtk-icon-theme-name=Adwaita' > "$XDG_CONFIG_HOME/gtk-4.0/settings.ini"
screens="/results/$theme"
mkdir -p "$screens"
fixture=$(mktemp -d)
printf 'ApplicationsMenuEntry=false\nJavaPath=/usr/bin/java\nLastHostname=%s\nSelectedInstance=survival\nShowGlobalGameTime=false\nInstanceIconSize=64\nMainWindowGeometry=960x540\nNewInstanceGeometry=960x540\nSettingsGeometry=960x540\nConsoleWindowGeometry=960x540\nAccountsDialogGeometry=960x540\n' "$HOSTNAME" > "$fixture/meshmc.cfg"
write_instance() {
  mkdir -p "$fixture/instances/$1"
  printf 'InstanceType=OneSix\nname=%s\niconKey=%s\n' "$2" "$3" > "$fixture/instances/$1/instance.cfg"
  printf '{"formatVersion":1,"components":[{"uid":"net.minecraft","version":"%s","cachedName":"Minecraft","cachedVersion":"%s","cachedVolatile":true}]}\n' "$4" "$4" > "$fixture/instances/$1/mmc-pack.json"
}
write_instance survival 'Survival' grass 1.21.11
write_instance creative 'Creative Builds' brick 1.21.11
write_instance redstone 'Redstone Lab' diamond 1.21.11
write_instance classic 'Classic Worlds' stone 1.12.2
write_instance exploration 'Exploration' enderpearl 1.21.11
write_instance building 'Building Studio' planks 1.21.11
write_instance shoreline 'Coastal Base' water 1.21.11
write_instance forest 'Forest Camp' fox 1.21.11
write_instance fabric 'Fabric Sandbox' fabricmc 1.21.11
write_instance forge 'Forge Lab' forge 1.20.1
write_instance snapshots 'Snapshots' gold 1.21.11
write_instance beta 'Beta Archive' netherstar 1.8.9
printf '{"formatVersion":"1","groups":{"Play":{"instances":["survival","creative","exploration","shoreline","forest"]},"Projects":{"instances":["redstone","building","fabric","forge"]},"Versions":{"instances":["classic","snapshots","beta"]}}}\n'  > "$fixture/instances/instgroups.json"
gsettings set org.gnome.desktop.wm.preferences button-layout ":close"
gsettings set org.gnome.desktop.interface color-scheme "prefer-$theme"
gsettings set org.gnome.desktop.interface font-name 'Adwaita Sans 11'
gsettings set org.gnome.desktop.interface monospace-font-name 'Adwaita Mono 11'
python3 /opt/meshmc-capture/fixture.py "$fixture"
if [[ "$stage" == first-run ]]; then
  fixture=$(mktemp -d)
  printf '%s\n' 'ApplicationsMenuEntry=false' 'MainWindowGeometry=960x540' > "$fixture/meshmc.cfg"
fi
export MESHMC_SHOT_COMMAND="$fixture/capture-command"
LD_PRELOAD="${MESHMC_SHOT_LIBRARY:-}" "$build_dir/src/meshmc" --dir "$fixture" > "/results/meshmc-$theme-$stage.log" 2>&1 &
launcher=$!
trap 'kill "$launcher" 2>/dev/null || true' EXIT
window() { timeout 16 xdotool search --all --onlyvisible --sync --pid "$launcher" --name "$1" | sed -n '1p'; }
capture() {
  local win=$1 name=$2 frame actual_width actual_height left right top bottom crop
  timeout 3 xdotool windowactivate --sync "$win" || xdotool windowraise "$win" windowfocus "$win"
  sleep 0.35
  printf '\n%s\n' "$name" >> "/results/geometry-$theme-$stage.log"
  xdotool getwindowgeometry "$win" >> "/results/geometry-$theme-$stage.log"
  xprop -id "$win" _GTK_FRAME_EXTENTS >> "/results/geometry-$theme-$stage.log" 2>&1 || true
  frame=$(xprop -id "$win" _GTK_FRAME_EXTENTS 2>/dev/null | sed -n 's/.* = //p')
  if [[ -n "$frame" ]]; then
    IFS=', ' read -r left right top bottom <<< "$frame"
    read -r actual_width actual_height < <(xdotool getwindowgeometry "$win" | sed -n 's/.*Geometry: \([0-9]*\)x\([0-9]*\).*/\1 \2/p')
    crop="$((actual_width - left - right))x$((actual_height - top - bottom))+$left+$top"
    magick import -window "$win" -crop "$crop" +repage -strip "$screens/$name.png"
  else
    magick import -window "$win" -strip "$screens/$name.png"
  fi
}
if [[ "$stage" == first-run ]]; then
  wizard=$(window 'MeshMC Quick Setup$')
  capture "$wizard" first-run-java
  printf 'close|MeshMC Quick Setup|unused\n' > "$MESHMC_SHOT_COMMAND.tmp"
  mv "$MESHMC_SHOT_COMMAND.tmp" "$MESHMC_SHOT_COMMAND"
  main=$(window '^MeshMC$')
  capture "$main" empty-library
  exit
fi
main=$(window '^MeshMC$')
capture "$main" library
"$build_dir/src/meshmc" --dir "$fixture" --import "$fixture/Birch Valley.mrpack"
dialog=$(window '^New Instance$')
capture "$dialog" import
xdotool key Escape
sleep 0.3
if xdotool getwindowname "$dialog" >/dev/null 2>&1; then
  xdotool mousemove --window "$dialog" 280 26 click 1
fi
sleep 1
xdotool windowfocus "$main" key ctrl+n
dialog=$(window '^New Instance$')
sleep 2.5
capture "$dialog" new-instance
xdotool key Escape
sleep 0.3
if xdotool getwindowname "$dialog" >/dev/null 2>&1; then
  xdotool mousemove --window "$dialog" 280 26 click 1
fi
sleep 1
xdotool windowfocus "$main" key ctrl+comma
preferences=$(window '^Preferences$')
capture "$preferences" preferences
xdotool key Escape
sleep 1
source /opt/meshmc-capture/pages.sh
CAPTURE_SH

COPY <<'PAGES_SH' /opt/meshmc-capture/pages.sh
send() {
  rm -f "$MESHMC_SHOT_COMMAND.result"
  printf '%s|%s|%s\n' "$1" "$2" "$3" > "$MESHMC_SHOT_COMMAND.tmp"
  mv "$MESHMC_SHOT_COMMAND.tmp" "$MESHMC_SHOT_COMMAND"
  for trial in {1..40}; do
    [[ -f "$MESHMC_SHOT_COMMAND" ]] || break
    sleep 0.05
  done
  if [[ "$(cat "$MESHMC_SHOT_COMMAND.result" 2>/dev/null)" != ok ]]; then
    printf 'Window command failed: %s (%s, %s)\n' "$1" "$2" "$3" >&2
    return 1
  fi
}
snap_native() {
  local win
  send prepare "$1" unused
  sleep 0.65
  if send snapshot "$1" "$screens/$2.png"; then
    return
  fi
  win=$(window "^$1$")
  capture "$win" "$2"
}
send action MeshMC edit
snap_native Survival instance
send close Survival unused
for page in 'mods|mods' 'worlds|worlds' 'notes|notes' 'instance-settings|instance-settings' 'screenshots|game-screenshots'; do
  send action MeshMC "${page%|*}"
  sleep 0.6
  win=$(window '^Survival$')
  capture "$win" "${page#*|}"
  send close Survival unused
done
send action MeshMC accounts
snap_native 'Minecraft Accounts' accounts
send close 'Minecraft Accounts' unused
send action MeshMC export
snap_native 'Export Instance' export-instance
send close 'Export Instance' unused
send action MeshMC shortcut
snap_native 'Create Shortcut' create-shortcut
send close 'Create Shortcut' unused
PAGES_SH

COPY --chmod=0755 <<'ENTRYPOINT_SH' /opt/meshmc-capture/in-container.sh
#!/bin/bash
set -euo pipefail
umask 022

if [[ ! -f /meshmc/meson.build || ! -d /meshmc/src ]]; then
  echo "Mount the MeshMC GTK checkout at /meshmc." >&2
  exit 2
fi
if [[ ! -d /output ]]; then
  echo "Mount an output directory at /output." >&2
  exit 2
fi
output_dir=$(mktemp -d /output/capture-XXXXXXXX)
ln -s "$output_dir" /results
printf 'Capturing into %s\n' "$output_dir"

finish() {
  if [[ "${MESHMC_RESULT_OWNER:-}" =~ ^[0-9]+:[0-9]+$ ]] &&
     chown -R "$MESHMC_RESULT_OWNER" "$output_dir" 2>/dev/null; then
    return
  fi
  chmod -R a+rX "$output_dir"
}
trap finish EXIT

export HOME=/tmp/meshmc-capture-home LANG=C.UTF-8 LC_ALL=C.UTF-8 GDK_DEBUG=no-portals
mkdir -p "$HOME" /tmp/meshmc /run/dbus
dbus-daemon --system --fork --nopidfile
# Mutter uses the headless login manager when there is no physical seat.
if [[ -d /run/systemd/seats ]]; then
  rmdir /run/systemd/seats
fi
tar -C /meshmc --exclude=./.git --exclude=./build --exclude=./doc/_build -cf - . |
  tar -C /tmp/meshmc -xf -
gnome-shell --version | tee /results/gnome-shell-version.txt
if ! { meson setup /tmp/meshmc-build /tmp/meshmc -Dhelp=auto &&
       meson compile -C /tmp/meshmc-build; } > /results/build.log 2>&1; then
  tail -60 /results/build.log >&2
  exit 1
fi

export MESHMC_SHOT_LIBRARY=/opt/meshmc-capture/window-driver.so

for theme in light dark; do
  mkdir -p "/results/$theme"
  for stage in library first-run; do
    echo "Capturing $theme / $stage"
    dbus-run-session -- bash /opt/meshmc-capture/session.sh /tmp/meshmc-build "$theme" "$stage"
  done
  for shot in library import new-instance preferences instance mods worlds notes instance-settings \
              game-screenshots accounts export-instance create-shortcut first-run-java empty-library; do
    if [[ ! -s "/results/$theme/$shot.png" ]]; then
      echo "Missing capture: $theme/$shot.png" >&2
      exit 1
    fi
  done
done
python3 - <<'PY_CHECK'
from hashlib import sha256
from pathlib import Path

for theme in ("light", "dark"):
    seen = {}
    for path in sorted((Path("/results") / theme).glob("*.png")):
        digest = sha256(path.read_bytes()).hexdigest()
        if digest in seen:
            raise SystemExit(f"Duplicate capture: {path} matches {seen[digest]}")
        seen[digest] = path
PY_CHECK
printf 'PNG files and logs are in %s\n' "$output_dir"
ENTRYPOINT_SH

RUN cc -shared -fPIC -Wall -Wextra -o /opt/meshmc-capture/window-driver.so \
      /opt/meshmc-capture/window-driver.c $(pkg-config --cflags --libs libadwaita-1) -ldl

ENTRYPOINT ["/opt/meshmc-capture/in-container.sh"]
