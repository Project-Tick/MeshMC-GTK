Building MeshMC
===============

There are two separate variants of MeshMC. First, choose which one you wish to compile. The table below shows which variant works in which environment.

.. list-table:: Supported platforms
   :header-rows: 1
   :widths: 25 25 25 25

   * - Variant
     - Linux
     - Windows
     - macOS
   * - GTK
     - :bdg-success-line:`Supported`
     - :bdg-danger-line:`Unsupported`
     - :bdg-warning-line:`Partial Support`
   * - Qt
     - :bdg-warning-line:`Partial Support`
     - :bdg-success-line:`Supported`
     - :bdg-success-line:`Supported`

.. tab-set::

    .. tab-item:: GTK
        :sync: gtk-build

        .. tab-set::

            .. tab-item:: Linux
                :sync: lin-g

                .. rubric:: Build dependencies
                    :class: sd-fs-5

                MeshMC GTK requires Meson 1.1 or later and a C11-compatible compiler.

                The following libraries are required:

                * GTK 4.12+
                * libadwaita 1.5+
                * libepoxy
                * GdkPixbuf
                * libwebp
                * GLib and GIO
                * libarchive
                * libxml2
                * JSON-GLib 1.10+
                * libsoup 3.4+

                The tomlc99 and hoedown dependencies are provided as Meson subprojects.

                .. rubric:: Debian and Ubuntu
                    :class: sd-fs-6

                .. code-block:: bash

                    sudo apt install build-essential meson ninja-build \
                      pkg-config gettext libgtk-4-dev libadwaita-1-dev \
                      libepoxy-dev libgdk-pixbuf-2.0-dev libwebp-dev \
                      libglib2.0-dev libarchive-dev libxml2-dev \
                      libjson-glib-dev libsoup-3.0-dev

                .. rubric:: Fedora
                    :class: sd-fs-6

                .. code-block:: bash

                    sudo dnf install gcc meson ninja-build \
                      pkgconf-pkg-config gettext gtk4-devel \
                      libadwaita-devel libepoxy-devel gdk-pixbuf2-devel \
                      libwebp-devel glib2-devel libarchive-devel \
                      libxml2-devel json-glib-devel libsoup3-devel

                .. rubric:: Arch Linux
                    :class: sd-fs-6

                .. code-block:: bash

                    sudo pacman -S --needed base-devel meson ninja \
                      pkgconf gettext gtk4 libadwaita libepoxy \
                      gdk-pixbuf2 libwebp glib2 libarchive \
                      libxml2 json-glib libsoup3 glib2-devel

                .. rubric:: Building from source
                    :class: sd-fs-5

                Clone the MeshMC repository:

                .. code-block:: bash

                    git clone --recursive https://gitlab.gnome.org/msduman/MeshMC.git
                    cd MeshMC

                Configure the project:

                .. code-block:: bash

                    meson setup build --buildtype=release

                Compile MeshMC:

                .. code-block:: bash

                    meson compile -C build

                Run the test suite:

                .. code-block:: bash

                    meson test -C build --print-errorlogs

                Install MeshMC:

                .. code-block:: bash

                    meson install -C build

            .. tab-item:: macOS
                :sync: osx-g

                .. rubric:: Build dependencies
                    :class: sd-fs-5

                :bdg-warning-line:`Partial Support`

                The macOS build is not guaranteed to provide the same functionality as the Linux build.

                Install the Xcode Command Line Tools:

                .. code-block:: bash

                    xcode-select --install

                Install the build dependencies using Homebrew:

                .. code-block:: bash

                    brew install meson ninja pkgconf gettext openjdk qrencode \
                      gtk4 libadwaita libepoxy gdk-pixbuf webp \
                      glib libarchive libxml2 json-glib libsoup \
                      glib-networking librsvg adwaita-icon-theme

                Add Gettext and the JDK to your path:

                .. code-block:: bash

                    export PATH="$(brew --prefix gettext)/bin:$(brew --prefix openjdk)/bin:$PATH"

                .. rubric:: Building from source
                    :class: sd-fs-5

                .. code-block:: bash

                    git clone --recursive https://gitlab.gnome.org/msduman/MeshMC.git
                    cd MeshMC
                    meson setup build --buildtype=release
                    meson compile -C build
                    meson test -C build --print-errorlogs
                    meson install -C build

                .. note::

                    A successful compilation does not necessarily mean that every feature works correctly on macOS.

    .. tab-item:: Qt
        :sync: qt-build

        .. tab-set::
        
            .. tab-item:: Windows
                :sync: win32

                .. rubric:: Dependencies
                    :class: sd-fs-5

                * A recent-ish operating system release
                    - Windows 7 (32-bit) or later
                * `Qt 5.6+ Development tools <http://qt-project.org/downloads>`_ -- Qt Online Installer for Windows
                    - http://download.qt.io/new_archive/qt/5.6/5.6.0/qt-opensource-windows-x86-mingw492-5.6.0.exe
                    - Download the MinGW version (MSVC version does not work).
                * `OpenSSL <https://github.com/IndySockets/OpenSSL-Binaries/tree/master/Archive/>`_ -- Win32 OpenSSL, version 1.0.2g (from 2016)
                    - https://github.com/IndySockets/OpenSSL-Binaries/raw/master/Archive/openssl-1.0.2g-i386-win32.zip
                    - the usual OpenSSL for Windows (http://slproweb.com/products/Win32OpenSSL.html) only provides the newest version of OpenSSL, and we need the 1.0.2g version
                    - **Download the 32-bit version, not 64-bit.**
                    - Microsoft Visual C++ 2008 Redist is required for this, there's a link on the OpenSSL download page above next to the main download.
                    - We use a custom build of OpenSSL that doesn't have this dependency. For normal development, the custom build is not necessary though.
                * `zlib 1.2+ <http://gnuwin32.sourceforge.net/packages/zlib.htm>`_ - the Setup is fine
                * `Java JDK 8 <https://adoptium.net/releases.html?variant=openjdk8>`_ - Use the MSI installer.
                * `CMake <http://www.cmake.org/cmake/resources/software.html>`_ -- Windows (Win32 Installer)

                    Ensure that OpenSSL, zlib, Java and CMake are on `PATH`.

                .. rubric:: Getting set up
                   :class: sd-fs-5

                .. rubric:: Installing Qt
                   :class: sd-fs-6

                1. Run the Qt installer
                2. Choose a place to install Qt (C:\Qt is the default),
                3. Choose the components you want to install
                    - You need Qt 5.6 (32 bit) ticked,
                    - You need Tools/Qt Creator ticked,
                    - Other components are selected by default, you can untick them if you don't need them.
                4. Accept the license agreements,
                5. Double check the install details and then click "Install"
                    - Installation can take a very long time, go grab a cup of tea or something and let it work.

                .. rubric:: Installing OpenSSL
                   :class: sd-fs-6

                6. Download .zip file from the link above.
                7. Unzip and add the directory to PATH, so CMake can find it.

                .. rubric:: Installing CMake
                   :class: sd-fs-6

                8. Run the CMake installer,
                9. It's easiest if you choose to add CMake to the PATH for all users,
                    - If you don't choose to do this, remember where you installed CMake.

                .. rubric:: Compile from command line on Windows
                   :class: sd-fs-6

                10. If you installed Qt with the web installer, there should be a shortcut called `Qt 5.4 for Desktop (MinGW 4.9 32-bit)` in the Start menu on Windows 7 and 10. Best way to find it is to search for it. Do note you cannot just use cmd.exe, you have to use the shortcut, otherwise the proper MinGW software will not be on the PATH.
                11. Once that is open, change into your user directory, and clone MeshMC by doing `git clone --recursive https://github.com/Project-Tick/MeshMC.git`, and change directory to the folder you cloned to.
                12. Make a build directory, and change directory to the directory and do `cmake -G "MinGW Makefiles" -DCMAKE_INSTALL_PREFIX=C:\Path\that\makes\sense\for\you`. By default, it will install to C:\Program Files (x86), which you might not want, if you want a local installation. If you want to install it to that directory, make sure to run the command window as administrator.
                13. Do `mingw32-make -jX`, where X is the number of cores your CPU has plus one.
                14. Now to wait for it to compile. This could take some time. Hopefully it compiles properly.
                15. Run the command `mingw32-make install`, and it should install MeshMC, to whatever the `-DCMAKE_INSTALL_PREFIX` was.
                16. In most cases, whenever compiling, the OpenSSL dll's aren't put into the directory to where MeshMC installs, meaning you cannot log in. The best way to fix this is just to do `copy C:\OpenSSL-Win32\*.dll C:\Where\you\installed\MeshMC\to`. This should copy the required OpenSSL dll's to log in.

            .. tab-item:: Linux
                :sync: lin

                .. rubric:: Build dependencies
                    :class: sd-fs-5

                * A recent-ish operating system release
                    - Ubuntu >= 14.04
                * A C++ compiler capable of building C++11 code.
                * Qt 5.6+ Development tools (http://qt-project.org/downloads) ("Qt Online Installer for Linux (64 bit)") or the equivalent from your package manager. It is always better to use the Qt from your distribution, as long as it has a new enough version. (for example, `qttools5-dev`)
                * cmake 3.1 or newer
                * zlib (for example, `zlib1g-dev`)
                * Java JDK 8 (for example, `openjdk-8-jdk`)
                * GL headers (for example, `libgl1-mesa-dev`)

                .. rubric:: Building from command line
                    :class: sd-fs-5

                You need a source folder, a build folder and an install folder.

                Let's say you want everything in `~/MeshMC/`:

                .. code-block:: bash

                    # make all the folders
                    mkdir ~/MeshMC && cd ~/MeshMC
                    mkdir build
                    mkdir install
                    # clone the complete source
                    git clone --recursive https://github.com/Project-Tick/MeshMC.git src
                    # configure the project
                    cd build
                    cmake -DCMAKE_INSTALL_PREFIX=../install ../src
                    # build & install (use -j with the number of cores your CPU has)
                    make -j8 install

                **NOTE:** If you want to treat all warnings as errors add -DCMAKE_BUILD_TYPE=Debug to the above cmake command

                You can use IDEs like KDevelop or QtCreator to open the CMake project if you want to work on the code.

                .. rubric:: Installing Qt using the installer (optional)
                    :class: sd-fs-5

                1. Run the Qt installer.
                2. Choose a place to install Qt.
                3. Choose the components you want to install.
                    - You need Qt 5.6.x 64-bit ticked.
                    - You need Tools/Qt Creator ticked.
                    - Other components are selected by default, you can untick them if you don't need them.
                4. Accept the license agreements.
                5. Double check the install details and then click "Install".
                    - Installation can take a very long time, go grab a cup of tea or something and let it work.

            .. tab-item:: macOS
                :sync: osx

                .. rubric:: Install prerequisites:
                    :class: sd-fs-5

                - A recent-ish operating system release
                    - macOS >= 10.8
                - Install XCode Command Line tools
                - Install the official build of CMake (https://cmake.org/download/)
                - Install JDK 8 (https://www.oracle.com/java/technologies/javase/javase-jdk8-downloads.html)
                - Get Qt 5.6 and install it (https://download.qt.io/new_archive/qt/5.6/5.6.3/)

                .. rubric:: XCode Command Line tools
                    :class: sd-fs-5

                If you don't have XCode CommandLine tools installed, you can install them by using this command in the Terminal App

                .. code-block:: bash

                    xcode-select --install

                .. rubric:: Build
                    :class: sd-fs-5

                Pick an installation path - this is where the final `.app` will be constructed when you run `make install`. Supply it as the `CMAKE_INSTALL_PREFIX` argument during CMake configuration.

                .. code-block:: bash

                    git clone --recursive https://github.com/Project-Tick/MeshMC.git
                    cd MeshMC
                    mkdir build
                    cd build
                    cmake \
                     -DCMAKE_C_COMPILER=/usr/bin/clang \
                     -DCMAKE_CXX_COMPILER=/usr/bin/clang++ \
                     -DCMAKE_BUILD_TYPE=Release \
                     -DCMAKE_INSTALL_PREFIX:PATH="$(dirname $PWD)/dist/" \
                     -DCMAKE_PREFIX_PATH="/path/to/Qt5.6/" \
                     -DQt5_DIR="/path/to/Qt5.6/" \
                     -DLauncher_LAYOUT=mac-bundle \
                     -DCMAKE_OSX_DEPLOYMENT_TARGET=10.7 \
                     ..
                    make install

                **Note:** The final app bundle may not run due to code signing issues, which need to be fixed with `codesign -fs -`.
