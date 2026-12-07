<p align="center">
  <img src="data/icons/hicolor/256x256/apps/org.projecttick.MeshMC.png" alt="MeshMC logo"/>
</p>

MeshMC
======

MeshMC is a custom launcher for Minecraft that focuses on predictability, long term stability and simplicity.

## Qt and GTK

MeshMC comes in two variations: Qt and GTK. The Qt version is suitable for any platform, while the GTK version is designed to integrate seamlessly with desktop environments based on GTK. Precompiled packages are available only for the Qt version; we do not provide them for the GTK version. You are, however, welcome to package MeshMC for any platform yourself.

### Qt

Repository: https://github.com/Project-Tick/MeshMC

You can access the builds [here](https://projecttick.org/download/builds/).

Licensed under Apache-2.0 and Microsoft Public License

### GTK

Repository: https://gitlab.gnome.org/YongDo-Hyun/MeshMC

[![Please do not theme this app](https://stopthemingmy.app/badge.svg)](https://stopthemingmy.app)

MeshMC does not guarantee Windows support for this variant, provides no support for it, and does not guarantee that it can be compiled.

Licensed under GNU General Public License version 2 or later

## Contributing

Contributions are welcome from all. This repository is managed in [GNOME GitLab](https://gitlab.gnome.org/YongDo-Hyun/MeshMC).

The [GNOME Code of Conduct](https://conduct.gnome.org/) applies to this project.

* Want to contribute code? Fork this project and send PR.
* Reporting a bug? Please submit it on the [GNOME GitLab Work Items](https://gitlab.gnome.org/YongDo-Hyun/MeshMC/-/work_items).
* If you get stuck or need help with anything at all, please use [GNOME GitLab Work Items](https://gitlab.gnome.org/YongDo-Hyun/MeshMC/-/work_items) system.

## Building and installing

See the [Meson packaging instructions](build-aux/packaging/README.md) for the macOS app bundle, Windows installer, and Linux desktop installation.

```sh
meson setup build
meson compile -C build
meson test -C build --print-errorlogs
```

Run the development build with `./build/src/meshmc`.

## Source tree

- `src/` contains the application, GResource manifests, and Java helpers.
- `data/` contains desktop and AppStream templates, icons, and runtime assets.
- `po/` contains the Gettext catalogs and source file list. Regenerate the template with `meson compile -C build meshmc-pot`.
- `tests/` contains the Meson test suites and fixtures.
- `subprojects/` contains the vendored C libraries. `build-aux/` contains Meson packaging and translation release helpers.
