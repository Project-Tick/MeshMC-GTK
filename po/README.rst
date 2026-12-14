Translating MeshMC
==================

MeshMC uses GNU Gettext. The UI, desktop entry and AppStream metadata share the ``meshmc`` domain. After adding a new catalog, list its locale in ``LINGUAS``. Add new translatable source files to ``POTFILES.in`` and mark C strings with ``_()`` or ``C_()``. Use ``NC_()`` for contextual strings that are translated when they are displayed.

Meson compiles the catalogs into ``.mo`` files. MeshMC loads them according to the system locale at startup. Restart the app after changing the system language.

.. code-block:: sh

   meson compile -C build meshmc-pot
   msgfmt --check --output-file=/dev/null po/tr.po

The Mallard user guide has separate catalogs in ``help/``. Configure the
build with ``-Dhelp=enabled`` and run the following command to extract its
strings. Name translated catalogs ``help/LOCALE.po`` and list their locales
in ``help/LINGUAS``.

.. code-block:: sh

   meson compile -C build help-org.gnome.gitlab.msduman.MeshMC-pot
