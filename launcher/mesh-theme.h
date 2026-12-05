#pragma once

#include "mesh-widgets.h"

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

typedef enum { MESH_THEME_COLORS, MESH_THEME_ICONS } MeshThemeKind;

typedef struct
{
  gchar *id, *folder, *title, *details, *error, *stylesheet;
  MeshThemeData *data;
  gboolean built_in, qt_stylesheet;
} MeshThemeEntry;

MeshThemeEntry *mesh_custom_theme_load (const gchar *folder);
void mesh_theme_entry_free (MeshThemeEntry *entry);
G_DEFINE_AUTOPTR_CLEANUP_FUNC (MeshThemeEntry, mesh_theme_entry_free)
gchar *mesh_theme_translate_qt_stylesheet (const gchar *source, const gchar *folder);
gboolean mesh_theme_parse_color (const gchar *text, GdkRGBA *color);
gchar *mesh_theme_reuse_summary (const gchar *source);
GPtrArray *mesh_theme_list_scan (const gchar *folder);
GPtrArray *mesh_icon_theme_list_scan (const gchar *folder);
GtkIconTheme *mesh_icon_theme_new (const gchar *built_in_path, const gchar *folder, const gchar *id);

typedef struct
{
  MeshThemeKind kind;
  gchar *id, *prefix;
} MeshThemeArchive;

MeshThemeArchive *mesh_theme_archive_inspect (const gchar *archive, GError **error);
void mesh_theme_archive_free (MeshThemeArchive *archive);
G_DEFINE_AUTOPTR_CLEANUP_FUNC (MeshThemeArchive, mesh_theme_archive_free)
gboolean mesh_theme_archive_install (const gchar *archive, const MeshThemeArchive *contents, const gchar *folder,
                                     gboolean replace, GError **error);
gboolean mesh_theme_archive_export (const gchar *folder, const gchar *archive, GError **error);

#define MESH_TYPE_THEME_MANAGER (mesh_theme_manager_get_type ())
G_DECLARE_FINAL_TYPE (MeshThemeManager, mesh_theme_manager, MESH, THEME_MANAGER, GObject)

MeshThemeManager *mesh_theme_manager_new (MeshSettings *settings, const gchar *directory, const gchar *built_in_icons, GdkDisplay *display);
void mesh_theme_manager_rescan (MeshThemeManager *manager);
const GPtrArray *mesh_theme_manager_entries (MeshThemeManager *manager, MeshThemeKind kind);
const MeshThemeEntry *mesh_theme_manager_entry (MeshThemeManager *manager, MeshThemeKind kind, const gchar *id);
const gchar *mesh_theme_manager_folder (MeshThemeManager *manager, MeshThemeKind kind);
const gchar *mesh_theme_manager_choice (MeshThemeManager *manager, MeshThemeKind kind);
MeshThemeAccentSource mesh_theme_manager_accent_source (MeshThemeManager *manager);
const GdkRGBA *mesh_theme_manager_custom_accent (MeshThemeManager *manager);
void mesh_theme_manager_system_accent (MeshThemeManager *manager, GdkRGBA *color);
void mesh_theme_manager_palette (MeshThemeManager *manager, const gchar *id, GdkRGBA colors[MESH_THEME_COLOR_COUNT]);
MeshThemeData *mesh_theme_manager_editor_data (MeshThemeManager *manager, const gchar *id);
void mesh_theme_manager_preview (MeshThemeManager *manager, const gchar *id, MeshThemeAccentSource source, const GdkRGBA *accent);
void mesh_theme_manager_restore (MeshThemeManager *manager);
gboolean mesh_theme_manager_choose (MeshThemeManager *manager, const gchar *id, MeshThemeAccentSource source, const GdkRGBA *accent, GError **error);
gboolean mesh_theme_manager_choose_icons (MeshThemeManager *manager, const gchar *id, GError **error);
GtkIconTheme *mesh_theme_manager_icons_for (MeshThemeManager *manager, const gchar *id);
GHashTable *mesh_theme_manager_log_colors (MeshThemeManager *manager);
GdkPaintable *mesh_theme_manager_lookup_icon (MeshThemeManager *manager, const gchar *name, gint size, gint scale);
GIcon *mesh_theme_manager_icon (MeshThemeManager *manager, const gchar *name);

G_END_DECLS
