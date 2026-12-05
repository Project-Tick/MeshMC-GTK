# Build and install MeshMC GTK

Use Meson 1.1 or later, Ninja, a C compiler, pkg-config, GNU Gettext, and a JDK on `PATH`. Meson builds the two launcher JARs alongside the executable at `build/src/meshmc` (`meshmc.exe` on Windows). Minecraft's Java runtime remains configurable in MeshMC.

## macOS

Build on macOS with the Xcode Command Line Tools and Homebrew. Install the build and GTK dependencies.

```sh
brew install meson ninja pkgconf gettext openjdk gtk4 libadwaita libepoxy json-glib \
  libarchive libsoup qrencode glib-networking librsvg adwaita-icon-theme ca-certificates webp
meson setup build --buildtype=release
meson compile -C build package-macos
```

The target creates `build/packages/MeshMC.app` for the build machine's architecture. It stages the Meson installation, copies the GTK libraries and runtime data, rewrites the library paths relative to the bundle, and verifies its ad hoc signature. You can move the bundle to another folder. Public distribution with Gatekeeper requires Developer ID signing and notarization.

## Windows

Build on 64-bit Windows from the **MSYS2 UCRT64** shell. Put a native Windows JDK on `PATH` and check that `javac -version` works. Install the UCRT64 packages in that shell.

```sh
pacman -S --needed mingw-w64-ucrt-x86_64-{gcc,binutils,meson,ninja,pkgconf,gettext-tools,gtk4,libadwaita,libepoxy,json-glib,libarchive,libxml2,libsoup3,qrencode,glib-networking,librsvg,adwaita-icon-theme,libwebp,nsis}
meson setup build --buildtype=release
meson compile -C build package-windows
```

The target stages the Meson installation and gathers the DLLs and GTK runtime data from the UCRT64 environment. NSIS writes `build/packages/MeshMC-Setup.exe`. It installs for the current user, adds a Start menu shortcut, and registers an uninstaller.

## Linux

Install the development packages for GTK 4 ≥ 4.12, libadwaita ≥ 1.5, GLib, GdkPixbuf, libwebp, libepoxy, json-glib ≥ 1.10, libarchive, libxml2, libsoup 3 ≥ 3.4, and libqrencode. Install glib-networking for HTTPS and desktop-file-utils for the desktop database.

```sh
meson setup build --buildtype=release --prefix="$HOME/.local"
meson compile -C build
meson install -C build
```

Meson installs the executable, desktop entry, AppStream metadata, icons, translations, and JARs. Launch from the app menu or run `$HOME/.local/bin/meshmc`. For a distribution package, configure the build with the intended prefix and stage the same install tree with `meson install -C build --destdir staging`.
