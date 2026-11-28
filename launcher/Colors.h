#pragma once

#include <glib.h>

G_BEGIN_DECLS

typedef struct
{
  double red, green, blue, alpha;
} MeshColor;

typedef struct
{
  MeshColor light3, light2, light1, color, dark1, dark2, dark3;
} MeshAccent;

double mesh_color_luminance (MeshColor color);
double mesh_color_contrast_ratio (MeshColor a, MeshColor b);
gboolean mesh_color_is_dark (MeshColor color);
MeshColor mesh_color_mix (MeshColor a, MeshColor b, double amount);
MeshColor mesh_color_in_hue_of (MeshColor background, double lightness);
MeshColor mesh_color_disabled (MeshColor color, MeshColor background, double amount);
MeshColor mesh_color_readable (MeshColor color, MeshColor background, double min_contrast);
MeshAccent mesh_accent_from_color (MeshColor color);

G_END_DECLS
