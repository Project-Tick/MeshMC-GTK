#include <math.h>

#include "mesh-colors.h"

static const MeshColor BLACK = { 0, 0, 0, 1 };
static const MeshColor WHITE = { 1, 1, 1, 1 };

static MeshColor
rgb (guint red, guint green, guint blue)
{
  return (MeshColor){ red / 255.0, green / 255.0, blue / 255.0, 1 };
}

static void
color_equal (MeshColor actual, MeshColor expected)
{
  g_assert_cmpfloat_with_epsilon (actual.red, expected.red, 1e-8);
  g_assert_cmpfloat_with_epsilon (actual.green, expected.green, 1e-8);
  g_assert_cmpfloat_with_epsilon (actual.blue, expected.blue, 1e-8);
  g_assert_cmpfloat_with_epsilon (actual.alpha, expected.alpha, 1e-8);
}

static void
luminance_and_contrast (void)
{
  g_assert_cmpfloat (mesh_color_luminance (BLACK), ==, 0.0);
  g_assert_cmpfloat (mesh_color_luminance (WHITE), ==, 1.0);
  g_assert_cmpfloat (mesh_color_luminance (rgb (0, 255, 0)), >, mesh_color_luminance (rgb (255, 0, 0)));
  g_assert_cmpfloat (mesh_color_luminance (rgb (255, 0, 0)), >, mesh_color_luminance (rgb (0, 0, 255)));
  g_assert_cmpfloat (mesh_color_contrast_ratio (BLACK, WHITE), ==, 21.0);
  g_assert_cmpfloat (mesh_color_contrast_ratio (WHITE, BLACK), ==, 21.0);
  g_assert_cmpfloat (mesh_color_contrast_ratio (rgb (119, 119, 119), rgb (119, 119, 119)), ==, 1.0);
  g_assert_true (mesh_color_is_dark (BLACK));
  g_assert_true (mesh_color_is_dark (rgb (49, 54, 59)));
  g_assert_true (mesh_color_is_dark (rgb (140, 28, 36)));
  g_assert_false (mesh_color_is_dark (WHITE));
  g_assert_false (mesh_color_is_dark (rgb (239, 239, 239)));
}

static void
mix_colors (void)
{
  const MeshColor transparent = { 0, 0, 0, 0 };
  color_equal (mesh_color_mix (transparent, WHITE, 0), transparent);
  color_equal (mesh_color_mix (transparent, WHITE, -1), transparent);
  color_equal (mesh_color_mix (transparent, WHITE, NAN), transparent);
  color_equal (mesh_color_mix (transparent, WHITE, 1), WHITE);
  color_equal (mesh_color_mix (transparent, WHITE, 2), WHITE);
  color_equal (mesh_color_mix (transparent, WHITE, 0.5), ((MeshColor){ 0.5, 0.5, 0.5, 0.5 }));
}

static void
readable_colors (void)
{
  const MeshColor purple = rgb (128, 0, 128);
  const MeshColor orange = rgb (255, 165, 0);
  const MeshColor dark = rgb (35, 38, 41);
  color_equal (mesh_color_readable (BLACK, WHITE, 4.5), BLACK);
  color_equal (mesh_color_readable (purple, WHITE, 4.5), purple);
  MeshColor actual = mesh_color_readable (orange, WHITE, 4.5);
  g_assert_cmpfloat (mesh_color_contrast_ratio (actual, WHITE), >=, 4.5);
  g_assert_cmpfloat (mesh_color_contrast_ratio (actual, WHITE), <, 4.7);
  g_assert_cmpfloat (mesh_color_luminance (actual), <, mesh_color_luminance (orange));
  actual = mesh_color_readable (purple, dark, 4.5);
  g_assert_cmpfloat (mesh_color_contrast_ratio (actual, dark), >=, 4.5);
  g_assert_cmpfloat (mesh_color_luminance (actual), >, mesh_color_luminance (purple));
  color_equal (mesh_color_readable (rgb (32, 32, 32), rgb (48, 48, 48), 21), WHITE);
  color_equal (mesh_color_readable (rgb (224, 224, 224), rgb (208, 208, 208), 21), BLACK);
  const MeshColor translucent = { 1, 165.0 / 255.0, 0, 100.0 / 255.0 };
  g_assert_cmpfloat (mesh_color_readable (translucent, WHITE, 4.5).alpha, ==, translucent.alpha);
}

static void
disabled_and_accent (void)
{
  const MeshColor window = rgb (49, 54, 59);
  const MeshColor blue = rgb (0, 120, 212);
  const MeshColor red = rgb (140, 28, 36);
  MeshColor disabled = mesh_color_disabled (blue, red, 0.6);
  g_assert_cmpfloat (disabled.red, >, disabled.blue);
  g_assert_cmpfloat (disabled.blue, >, disabled.green);
  color_equal (mesh_color_disabled (WHITE, window, 0), WHITE);
  disabled = mesh_color_disabled (WHITE, window, 1);
  g_assert_cmpfloat_with_epsilon (disabled.red, window.red, 1.0 / 255.0);
  g_assert_cmpfloat_with_epsilon (disabled.green, window.green, 1.0 / 255.0);
  g_assert_cmpfloat_with_epsilon (disabled.blue, window.blue, 1.0 / 255.0);
  const MeshAccent accent = mesh_accent_from_color (blue);
  color_equal (accent.color, blue);
  g_assert_cmpfloat (mesh_color_luminance (accent.light2), >, mesh_color_luminance (accent.color));
  g_assert_cmpfloat (mesh_color_luminance (accent.dark2), <, mesh_color_luminance (accent.color));
}

gint
main (gint argc, gchar **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/colors/luminance-and-contrast", luminance_and_contrast);
  g_test_add_func ("/colors/mix", mix_colors);
  g_test_add_func ("/colors/readable", readable_colors);
  g_test_add_func ("/colors/disabled-and-accent", disabled_and_accent);
  return g_test_run ();
}
