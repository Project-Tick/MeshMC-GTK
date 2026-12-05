<p align="center">
  <img src="data/icons/hicolor/256x256/apps/org.projecttick.MeshMC.png" alt="MeshMC logo"/>
</p>

MeshMC GTK
==========

MeshMC is a custom launcher for Minecraft that focuses on predictability, long term stability and simplicity.

## Contributing

Contributions are welcome from all. This repository is managed in [GNOME GitLab](https://gitlab.gnome.org/YongDo-Hyun/MeshMC).

* Want to contribute code? Fork this project and send PR.
* Reporting a bug? Please submit it on the [GNOME GitLab Work Items](https://gitlab.gnome.org/YongDo-Hyun/MeshMC/-/work_items).
* Is there a part of MeshMC that's not translated? See the [Crowdin](https://crowdin.com/project/projtlauncher) page.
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

<!-- 
### Code formatting
Just follow the existing formatting.

In general, in order of importance:
* Make sure your IDE is not messing up line endings or whitespace and avoid using linters.
* Prefer readability over dogma.
* Keep to the existing formatting.
* Indent with 4 space unless it's in a submodule.
* Keep lists (of arguments, parameters, initializers...) as lists, not paragraphs. It should either read from top to bottom, or left to right. Not both. -->
