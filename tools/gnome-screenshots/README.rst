MeshMC GNOME screenshots
========================

The standalone Dockerfile builds a Fedora 45 image with GNOME Shell and
the capture tools. At runtime, it builds MeshMC GTK from the mounted
checkout and captures 15 windows and views per theme on a 1280×840
virtual monitor.

Build the image from the MeshMC checkout. The Dockerfile can also be
copied to another machine and passed to Docker on standard input.

.. code-block:: sh

   docker build -t meshmc-gnome-screenshots:fedora45 - < tools/gnome-screenshots/Dockerfile

Run it with the source mounted read-only at ``/meshmc`` and the destination
mounted at ``/output``. The optional ``MESHMC_RESULT_OWNER`` sets the host
ownership of the generated files on Linux.

.. code-block:: sh

   mkdir -p "$PWD/build/gnome-screenshots"
   docker run --rm \
     --env "MESHMC_RESULT_OWNER=$(id -u):$(id -g)" \
     --mount "type=bind,source=$PWD,target=/meshmc,readonly" \
     --mount "type=bind,source=$PWD/build/gnome-screenshots,target=/output" \
     meshmc-gnome-screenshots:fedora45

Each run creates a new ``capture-…/`` directory with ``light/``, ``dark/``, the
GNOME Shell version, and build and capture logs. The image includes the
capture scripts, window driver, and sample profile generator. Overlays
inside the main window, such as Choose Icon and About, need a manual
capture.
