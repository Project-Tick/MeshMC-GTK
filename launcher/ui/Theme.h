#pragma once

#include "ui/Widgets.h"

G_BEGIN_DECLS

typedef enum
{
  MESH_THEME_WINDOW,
  MESH_THEME_WINDOW_TEXT,
  MESH_THEME_BASE,
  MESH_THEME_ALTERNATE_BASE,
  MESH_THEME_TEXT,
  MESH_THEME_BUTTON,
  MESH_THEME_BUTTON_TEXT,
  MESH_THEME_HIGHLIGHT,
  MESH_THEME_HIGHLIGHTED_TEXT,
  MESH_THEME_LINK,
  MESH_THEME_TOOLTIP_BASE,
  MESH_THEME_TOOLTIP_TEXT,
  MESH_THEME_BRIGHT_TEXT,
  MESH_THEME_COLOR_COUNT
} MeshThemeColor;

typedef struct
{
  gchar *name;
  GdkRGBA colors[MESH_THEME_COLOR_COUNT];
  guint set_colors;
  GHashTable *logs;
} MeshThemeData;

MeshThemeData *mesh_theme_data_new (const gchar *name);
MeshThemeData *mesh_theme_data_copy (const MeshThemeData *theme);
void mesh_theme_data_free (MeshThemeData *theme);
G_DEFINE_AUTOPTR_CLEANUP_FUNC (MeshThemeData, mesh_theme_data_free)

const gchar *mesh_theme_color_key (MeshThemeColor role);
const gchar *const *mesh_theme_log_levels (void);
void mesh_theme_default_colors (gboolean dark, GdkRGBA colors[MESH_THEME_COLOR_COUNT]);
void mesh_theme_effective_colors (const MeshThemeData *theme, GdkRGBA colors[MESH_THEME_COLOR_COUNT]);
MeshThemePreviewPalette mesh_theme_preview_palette (const GdkRGBA colors[MESH_THEME_COLOR_COUNT]);
void mesh_theme_quick_colors (MeshThemeData *theme, const GdkRGBA *background, const GdkRGBA *text, const GdkRGBA *accent);
gchar *mesh_theme_free_id (const gchar *folder, const gchar *name, const gchar *const *reserved);
gboolean mesh_theme_write (const gchar *folder, const gchar *id, const MeshThemeData *theme, const gchar *copy_from, GError **error);

GtkWindow *mesh_theme_editor_dialog_new (GtkWindow *parent, const gchar *folder, const gchar *id, const gchar *copy_from, const MeshThemeData *initial, const gchar *const *reserved, const gchar *font, gint font_size);
const gchar *mesh_theme_editor_dialog_saved_id (GtkWindow *window);

G_END_DECLS
