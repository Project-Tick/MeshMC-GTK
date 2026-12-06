/*
 * MeshMC - Minecraft Launcher
 * Copyright (C) 2026 Mehmet Samet Duman
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with this program; if not, write to the Free Software Foundation, Inc.,
 * 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.
 */

#include "mesh-colors.h"

#include <math.h>

typedef struct
{
  gdouble hue, saturation, lightness;
} HslColor;

static gdouble
linear (gdouble component)
{
  return component <= 0.03928 ? component / 12.92 : pow ((component + 0.055) / 1.055, 2.4);
}

static gdouble
interpolate (gdouble from, gdouble to, gdouble amount)
{
  return from + (to - from) * amount;
}

/* Preserve the channel precision used by existing launcher themes. */
static gdouble
round_channel (gdouble channel)
{
  return round (channel * 65535.0) / 65535.0;
}

static HslColor
to_hsl (MeshColor color)
{
  const gdouble high = fmax (color.red, fmax (color.green, color.blue));
  const gdouble low = fmin (color.red, fmin (color.green, color.blue));
  const gdouble chroma = high - low;
  const gdouble lightness = (high + low) / 2.0;
  HslColor hsl = { 0.0, 0.0, round_channel (lightness) };
  if (chroma == 0.0)
    return hsl;

  const gdouble range = lightness <= 0.5 ? high + low : (1.0 - high) + (1.0 - low);
  hsl.saturation = round_channel (fmin (chroma / range, 1.0));
  if (high == color.red)
    hsl.hue = (color.green - color.blue) / chroma;
  else if (high == color.green)
    hsl.hue = (color.blue - color.red) / chroma + 2.0;
  else
    hsl.hue = (color.red - color.green) / chroma + 4.0;
  if (hsl.hue < 0.0)
    hsl.hue += 6.0;
  hsl.hue = round (hsl.hue * 6000.0) / 6000.0;
  return hsl;
}

static gdouble
hsl_channel (HslColor hsl, gdouble offset)
{
  const gdouble position = fmod (offset + 2.0 * hsl.hue, 12.0);
  const gdouble amplitude = hsl.saturation * fmin (hsl.lightness, 1.0 - hsl.lightness);
  const gdouble channel = hsl.lightness - amplitude * fmax (-1.0, fmin (fmin (position - 3.0, 9.0 - position), 1.0));
  return round_channel (fmax (0.0, fmin (channel, 1.0)));
}

static MeshColor
from_hsl (HslColor hsl, gdouble alpha)
{
  hsl.lightness = round_channel (hsl.lightness);
  return (MeshColor){ hsl_channel (hsl, 0.0), hsl_channel (hsl, 8.0), hsl_channel (hsl, 4.0), alpha };
}

gdouble
mesh_color_luminance (MeshColor color)
{
  return 0.2126 * linear (color.red) + 0.7152 * linear (color.green) + 0.0722 * linear (color.blue);
}

gdouble
mesh_color_contrast_ratio (MeshColor a, MeshColor b)
{
  const gdouble la = mesh_color_luminance (a);
  const gdouble lb = mesh_color_luminance (b);
  return (fmax (la, lb) + 0.05) / (fmin (la, lb) + 0.05);
}

gboolean
mesh_color_is_dark (MeshColor color)
{
  /* Black and white text have equal contrast at this luminance. */
  return mesh_color_luminance (color) < sqrt (1.05 * 0.05) - 0.05;
}

MeshColor
mesh_color_mix (MeshColor a, MeshColor b, gdouble amount)
{
  if (!(amount > 0.0))
    return a;
  if (amount >= 1.0)
    return b;
  return (MeshColor){
    interpolate (a.red, b.red, amount),
    interpolate (a.green, b.green, amount),
    interpolate (a.blue, b.blue, amount),
    interpolate (a.alpha, b.alpha, amount),
  };
}

MeshColor
mesh_color_in_hue_of (MeshColor background, gdouble lightness)
{
  HslColor hsl = to_hsl (background);
  hsl.lightness = fmax (0.0, fmin (lightness, 1.0));
  return from_hsl (hsl, 1.0);
}

MeshColor
mesh_color_disabled (MeshColor color, MeshColor background, gdouble amount)
{
  const gdouble lightness = interpolate (to_hsl (color).lightness, to_hsl (background).lightness, amount);
  return mesh_color_in_hue_of (background, lightness);
}

MeshColor
mesh_color_readable (MeshColor color, MeshColor background, gdouble min_contrast)
{
  if (mesh_color_contrast_ratio (color, background) >= min_contrast)
    return color;

  HslColor hsl = to_hsl (color);
  gdouble original = hsl.lightness;
  gdouble readable = mesh_color_is_dark (background) ? 1.0 : 0.0;
  hsl.lightness = readable;
  if (mesh_color_contrast_ratio (from_hsl (hsl, color.alpha), background) < min_contrast)
    return from_hsl (hsl, color.alpha);

  /* With hue and saturation fixed, luminance increases with lightness. */
  for (gint i = 0; i < 16; ++i)
    {
      hsl.lightness = (original + readable) / 2.0;
      if (mesh_color_contrast_ratio (from_hsl (hsl, color.alpha), background) >= min_contrast)
        readable = hsl.lightness;
      else
        original = hsl.lightness;
    }
  hsl.lightness = readable;
  return from_hsl (hsl, color.alpha);
}

MeshAccent
mesh_accent_from_color (MeshColor color)
{
  const MeshColor white = { 1.0, 1.0, 1.0, 1.0 };
  const MeshColor black = { 0.0, 0.0, 0.0, 1.0 };
  return (MeshAccent){
    .light3 = mesh_color_mix (color, white, 0.7),
    .light2 = mesh_color_mix (color, white, 0.5),
    .light1 = mesh_color_mix (color, white, 0.25),
    .color = color,
    .dark1 = mesh_color_mix (color, black, 0.2),
    .dark2 = mesh_color_mix (color, black, 0.4),
    .dark3 = mesh_color_mix (color, black, 0.6),
  };
}
