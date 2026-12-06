# Translating MeshMC

MeshMC uses GNU Gettext. The UI, desktop entry and AppStream metadata share the `meshmc` domain. After adding a new catalog, list its locale in `LINGUAS`. Add new translatable source files to `POTFILES.in` and mark C strings with the existing `mesh_tr` helpers.

```sh
meson compile -C build meshmc-pot
msgfmt --check --output-file=/dev/null po/tr.po
```

Submit translation changes through merge requests on [GNOME GitLab](https://gitlab.gnome.org/YongDo-Hyun/MeshMC/-/merge_requests).
