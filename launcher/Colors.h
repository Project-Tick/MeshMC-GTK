#pragma once

#include <glib.h>

G_BEGIN_DECLS

typedef struct
{
  gdouble red, green, blue, alpha;
} MeshColor;

typedef struct
{
  MeshColor light3, light2, light1, color, dark1, dark2, dark3;
} MeshAccent;

gdouble mesh_color_luminance (MeshColor color);
gdouble mesh_color_contrast_ratio (MeshColor a, MeshColor b);
gboolean mesh_color_is_dark (MeshColor color);
MeshColor mesh_color_mix (MeshColor a, MeshColor b, gdouble amount);
MeshColor mesh_color_in_hue_of (MeshColor background, gdouble lightness);
MeshColor mesh_color_disabled (MeshColor color, MeshColor background, gdouble amount);
MeshColor mesh_color_readable (MeshColor color, MeshColor background, gdouble min_contrast);
MeshAccent mesh_accent_from_color (MeshColor color);

G_END_DECLS
