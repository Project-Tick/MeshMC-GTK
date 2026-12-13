# MeshMC documentation build configuration.

project = 'MeshMC'
copyright = '2026, Mehmet Samet Duman'
author = 'Mehmet Samet Duman'

# Markdown sources through the MyST parser; man/meshmc.rst stays reST
# because the man builder expects it.
extensions = [
    'myst_parser',
    'sphinx_design',
]

myst_heading_anchors = 3

myst_enable_extensions = [
    'colon_fence',
]

html_theme = 'furo'

# The single man page; the section number comes from the last tuple element
# and the description becomes the generated NAME section.
man_pages = [
    ('man/meshmc', 'meshmc', 'a launcher and instance manager for Minecraft.', [author], 1),
]
