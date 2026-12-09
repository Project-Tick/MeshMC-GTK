MESHMC(1)
=========

SYNOPSIS
--------
**meshmc** [*OPTIONS*]


DESCRIPTION
-----------
MeshMC is a custom launcher for Minecraft that allows you to easily manage
multiple installations of Minecraft at once. It also allows you to easily
install and remove mods by simply dragging and dropping.
Here are the current features of MeshMC.

Additionally, if you place a portable.txt file in the root directory of
MeshMC, portable mode will be activated.

OPTIONS
-------

-h, --help
   Display this help and exit.

-V, --version
   Display program version and exit.

-d, --dir directory
   Use the supplied folder as application root (use '.' for current).

-l, --launch instance
   Launch the specified instance (by instance ID).

-s, --server address
   Join the specified server on launch.

-w, --world world
   Join the singleplayer world with the specified folder name on launch.

-a, --profile profile
   Use the account specified by its profile name.

-o, --offline
   Launch offline.

-n, --name name
   When launching offline, use the specified name.

-I, --import archive
   Import instance from specified zip (local path or URL).

EXIT STATUS
-----------

0
   Success

1
   Failure (syntax or usage error; configuration error; unexpected error).

BUGS
----
<https://gitlab.gnome.org/YongDo-Hyun/MeshMC/issues>

RESOURCES
---------
GitHub: <https://gitlab.gnome.org/YongDo-Hyun/MeshMC>

Main website: <https://projecttick.org/gtk>

AUTHORS
-------
Mehmet Samet Duman <yongdohyun@projecttick.org>
