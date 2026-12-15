.. image:: data/icons/hicolor/256x256/apps/org.gnome.gitlab.msduman.MeshMC.png
   :alt: MeshMC logo
   :align: center

MeshMC
======

MeshMC is a custom launcher for Minecraft that focuses on predictability, long term stability and simplicity.

Qt and GTK
----------

MeshMC comes in two variations. The GTK edition uses GTK 4 and Libadwaita. The Qt edition is maintained in a separate repository.

Qt
~~

Repository: https://github.com/Project-Tick/MeshMC

You can access the builds `here <https://projecttick.org/download/builds/>`__. This variant of MeshMC supports all platforms. On Linux, install it from `Flathub <https://flathub.org/apps/org.projecttick.MeshMC>`__.

Playing the full game requires a Microsoft account that owns Minecraft: Java Edition. MeshMC can organize instances and import modpacks before sign-in.

Licensed under Apache-2.0 and Microsoft Public License

GTK
~~~

Repository: https://gitlab.gnome.org/msduman/MeshMC

.. image:: https://stopthemingmy.app/badge.svg
   :alt: Please do not theme this app
   :target: https://stopthemingmy.app/

The GTK variant of MeshMC supports Linux and macOS. On Linux, install it from `Flathub <https://flathub.org/apps/org.gnome.gitlab.msduman.MeshMC>`__.

Playing the full game requires a Microsoft account that owns Minecraft: Java Edition. MeshMC can organize instances and import modpacks before sign-in.

Licensed under GNU General Public License version 2 or later

Contributing
------------

Contributions are welcome from all. This repository is managed in `GNOME GitLab <https://gitlab.gnome.org/msduman/MeshMC>`__.

The `GNOME Code of Conduct <https://conduct.gnome.org/>`__ applies to this project.

* Want to contribute code? Fork this project and send PR.
* Reporting a bug? Please submit it on the `GNOME GitLab Work Items <https://gitlab.gnome.org/msduman/MeshMC/-/work_items>`__.
* If you get stuck or need help with anything at all, please use `GNOME GitLab Work Items <https://gitlab.gnome.org/msduman/MeshMC/-/work_items>`__ system.

Building and installing
-----------------------

See the `build instructions <doc/development/build.rst>`__ for platform dependencies. MeshMC GTK uses the standard Meson install layout on Linux and macOS.

.. code-block:: sh

   meson setup build --prefix="$HOME/.local"
   meson compile -C build
   meson test -C build --print-errorlogs
   meson install -C build

Run the development build with ``./build/src/meshmc``.
