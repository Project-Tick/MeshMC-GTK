#pragma once

#include <gtk/gtk.h>

#include "Colors.h"
#include "VersionProxyModel.h"
#include "java/JavaInstallList.h"
#include "launch/LogModel.h"
#include "meta/Index.h"
#include "minecraft/mod/Mod.h"
#include "modplatform/ContentProviderModel.h"
#include "tasks/Task.h"
#include "translations/TranslationsModel.h"

G_BEGIN_DECLS

GtkWidget *mesh_progress_widget_new (void);
void mesh_progress_widget_start (GtkWidget *widget, MeshTask *task);
gboolean mesh_progress_widget_exec (GtkWidget *widget, MeshTask *task);

GtkWidget *mesh_task_step_progress_bar_new (void);
void mesh_task_step_progress_bar_set_step (GtkWidget *widget, const MeshTaskStepProgress *step);

/* Shared by the task progress widgets. */
void mesh_task_progress_bar_update (GtkProgressBar *bar, gint64 current, gint64 total, gboolean busy);

GtkWidget *mesh_custom_commands_new (gboolean checkable, gboolean checked, const gchar *prelaunch, const gchar *wrapper, const gchar *postexit);
gboolean mesh_custom_commands_checked (GtkWidget *widget);
const gchar *mesh_custom_commands_prelaunch (GtkWidget *widget);
const gchar *mesh_custom_commands_wrapper (GtkWidget *widget);
const gchar *mesh_custom_commands_postexit (GtkWidget *widget);

GtkWidget *mesh_detail_row_delegate_new (GtkWidget *picture, const gchar *title, const gchar *details);

GtkWidget *mesh_log_view_new (void);
void mesh_log_view_set_model (GtkWidget *widget, MeshLogModel *model);
MeshLogModel *mesh_log_view_model (GtkWidget *widget);
void mesh_log_view_set_wrap (GtkWidget *widget, gboolean wrap);
void mesh_log_view_scroll_to_bottom (GtkWidget *widget);
gboolean mesh_log_view_find (GtkWidget *widget, const gchar *query, gboolean reverse);
/* colors maps level names to GdkRGBA values. The widget copies the entries. */
void mesh_log_view_add_provider (GtkWidget *widget, GtkStyleProvider *provider);
void mesh_log_view_set_palette (GtkWidget *widget, const GdkRGBA *background);
void mesh_log_view_set_style (GtkWidget *widget, const gchar *family, gint size, GHashTable *colors);

GtkWidget *mesh_console_preview_new (void);
void mesh_console_preview_refresh (GtkWidget *preview);

typedef struct
{
  const gchar *id;
  const gchar *title;
  const gchar *help;
  GIcon *icon;
  GtkWidget *content;
  gboolean (*should_display) (GtkWidget *);
  gboolean (*apply) (GtkWidget *, GError **);
  void (*opened) (GtkWidget *);
  void (*closed) (GtkWidget *);
} MeshPageSpec;

GtkWidget *mesh_page_container_new (void);
void mesh_page_container_add (GtkWidget *container, const MeshPageSpec *spec);
gboolean mesh_page_container_select (GtkWidget *container, const gchar *id);
void mesh_page_container_refresh (GtkWidget *container);
void mesh_page_container_set_sidebar_visible (GtkWidget *container, gboolean visible);
void mesh_page_container_add_buttons (GtkWidget *container, GtkWidget *buttons);
void mesh_page_container_set_callbacks (GtkWidget *container,
                                        void (*changed) (GtkWidget *, GtkWidget *, GtkWidget *, gpointer),
                                        gboolean (*request_close) (GtkWidget *, gpointer),
                                        gpointer data);
gboolean mesh_page_container_request_close (GtkWidget *container);
gboolean mesh_page_container_save (GtkWidget *container, GError **error);
gboolean mesh_page_container_prepare_close (GtkWidget *container, GError **error);
gboolean mesh_page_container_help (GtkWidget *container, GError **error);

GtkWidget *mesh_language_selection_widget_new (MeshTranslationsModel *translations, SoupSession *session, MeshHttpCache *cache);
const gchar *mesh_language_selection_widget_selected (GtkWidget *widget);
void mesh_language_selection_widget_retranslate (GtkWidget *widget);

GtkWidget *mesh_version_list_view_new (MeshVersionProxy *proxy);
void mesh_version_list_view_set_empty_text (GtkWidget *widget, const gchar *text);
GtkSingleSelection *mesh_version_list_view_selection (GtkWidget *widget);
void mesh_version_list_view_select (GtkWidget *widget, guint position);
void mesh_version_list_view_expand_column (GtkWidget *widget, guint index);

GtkWidget *mesh_version_select_widget_new (MeshVersionProxy *proxy);
void mesh_version_select_widget_initialize (GtkWidget *widget, MeshVersionList *source);
void mesh_version_select_widget_reload (GtkWidget *widget);
void mesh_version_select_widget_set_current (GtkWidget *widget, const gchar *version);
void mesh_version_select_widget_set_empty_text (GtkWidget *widget, const gchar *empty, const gchar *error);
GtkSingleSelection *mesh_version_select_widget_selection (GtkWidget *widget);
MeshBaseVersion *mesh_version_select_widget_selected (GtkWidget *widget);
void mesh_version_select_widget_expand_column (GtkWidget *widget, guint index);
gboolean mesh_version_select_widget_has_versions (GtkWidget *widget);

GtkWidget *mesh_error_frame_new (void);
void mesh_error_frame_set (GtkWidget *widget, const gchar *title, const gchar *description);

void mesh_error_frame_set_title_markup (GtkWidget *widget, const gchar *title, const gchar *description);
GtkWidget *mesh_mc_mod_info_frame_new (void);
void mesh_mc_mod_info_frame_update (GtkWidget *widget, MeshMod *mod);

GtkWidget *mesh_check_combo_box_new (const gchar *placeholder);
GStrv mesh_check_combo_box_checked (GtkWidget *widget);
void mesh_check_combo_box_set_items (GtkWidget *widget, const gchar *const *items);
void mesh_check_combo_box_set_checked (GtkWidget *widget, const gchar *const *items);
void mesh_check_combo_box_set_text (GtkWidget *widget, const gchar *placeholder, const gchar *separator);
void mesh_check_combo_box_set_changed (GtkWidget *widget, void (*changed) (GtkWidget *, const gchar *const *, gpointer), gpointer data);

typedef void (*MeshContentFilterChanged) (GtkWidget *widget, gboolean search_changed, gpointer data);
GtkWidget *mesh_content_filter_widget_new (MeshContentType type, const gchar *version, const gchar *loader, gboolean extended, MeshMetaIndex *metadata);
void mesh_content_filter_widget_set_changed (GtkWidget *widget, MeshContentFilterChanged changed, gpointer data);
void mesh_content_filter_widget_set_categories (GtkWidget *widget, GPtrArray *categories);
/* Returned arrays are borrowed until the next search snapshot or instance disposal. */
MeshContentFilters mesh_content_filter_widget_search (GtkWidget *widget);
gboolean mesh_content_filter_widget_allows_channel (GtkWidget *widget, const gchar *channel);
gboolean mesh_content_filter_widget_hides_installed (GtkWidget *widget);

/* Positions match the updater order: Latest, Testing, Stable. */
GtkWidget *mesh_update_tier_widget_new (void);
guint mesh_update_tier_widget_tier (GtkWidget *widget);
void mesh_update_tier_widget_set_tier (GtkWidget *widget, guint position);
void mesh_update_tier_widget_set_builds (GtkWidget *widget, gint64 latest, gint64 testing, gint64 stable);
void mesh_update_tier_widget_set_changed (GtkWidget *widget, void (*changed) (GtkWidget *, guint, gpointer), gpointer data);
void mesh_update_tier_widget_retranslate (GtkWidget *widget);

GtkListItemFactory *mesh_project_item_delegate_new (MeshContentProviderModel *model,
                                                    void (*toggle) (MeshContentProject *, gboolean, gpointer),
                                                    gpointer data);

typedef enum
{
  MESH_JAVA_WIDGET_UNSET,
  MESH_JAVA_WIDGET_PENDING,
  MESH_JAVA_WIDGET_VALID,
  MESH_JAVA_WIDGET_NOT_FOUND,
  MESH_JAVA_WIDGET_INVALID,
} MeshJavaWidgetStatus;

GtkWidget *mesh_java_settings_widget_new (MeshJavaInstallList *list, const gchar *jar, const gchar *directory, gint available_memory, gint min, gint max, gint permgen);
void mesh_java_settings_widget_refresh (GtkWidget *widget);
MeshJavaWidgetStatus mesh_java_settings_widget_status (GtkWidget *widget);
const gchar *mesh_java_settings_widget_path (GtkWidget *widget);
void mesh_java_settings_widget_memory (GtkWidget *widget, gint *min, gint *max, gint *permgen);

typedef enum
{
  MESH_JAVA_VALIDATE_BLOCKED,
  MESH_JAVA_VALIDATE_WITHOUT_JAVA,
  MESH_JAVA_VALIDATE_READY,
} MeshJavaValidation;

void mesh_java_settings_widget_validate_async (GtkWidget *widget, GCancellable *cancel, GAsyncReadyCallback callback, gpointer data);
MeshJavaValidation mesh_java_settings_widget_validate_finish (GtkWidget *widget, GAsyncResult *result, GError **error);

typedef void (*MeshDescriptionLinkActivated) (GtkWidget *, const gchar *, gpointer);
GtkWidget *mesh_project_description_page_new (SoupSession *session, MeshHttpCache *cache);
void mesh_project_description_page_set_html (GtkWidget *widget, const gchar *html, const gchar *base_uri);
void mesh_project_description_page_set_cache_bucket (GtkWidget *widget, const gchar *bucket);
void mesh_project_description_page_set_link_handler (GtkWidget *widget, MeshDescriptionLinkActivated callback, gpointer data);

typedef enum
{
  MESH_COLOR_EDIT_PREVIEW,
  MESH_COLOR_EDIT_COMMITTED,
  MESH_COLOR_EDIT_ABANDONED,
  MESH_COLOR_EDIT_PICK,
} MeshColorEditEvent;
typedef void (*MeshColorEditChanged) (GtkWidget *, MeshColorEditEvent, const GdkRGBA *, gpointer);
GtkWidget *mesh_color_edit_new (void);
void mesh_color_edit_set_color (GtkWidget *widget, const GdkRGBA *color, const GdkRGBA *shown);
const GdkRGBA *mesh_color_edit_color (GtkWidget *widget);
GtkEntry *mesh_color_edit_entry (GtkWidget *widget);
gboolean mesh_color_edit_abandon (GtkWidget *widget);
void mesh_color_edit_set_changed (GtkWidget *widget, MeshColorEditChanged changed, gpointer data);

typedef struct
{
  const gchar *id;
  const gchar *title;
  const gchar *details;
  GtkWidget *preview;
  gboolean selectable;
} MeshThemeRowSpec;

typedef void (*MeshThemeRowChanged) (GtkWidget *, const gchar *, gpointer);
typedef void (*MeshThemeRowMenu) (GtkWidget *, const gchar *, GtkWidget *, const GdkRectangle *, gpointer);
GtkWidget *mesh_theme_rows_new (void);
void mesh_theme_rows_set_entries (GtkWidget *widget, const MeshThemeRowSpec *entries, gsize length);
void mesh_theme_rows_set_selected (GtkWidget *widget, const gchar *id);
const gchar *mesh_theme_rows_selected (GtkWidget *widget);
void mesh_theme_rows_set_callbacks (GtkWidget *widget, MeshThemeRowChanged changed, MeshThemeRowMenu menu, gpointer data);

GtkWidget *mesh_icon_theme_selection_widget_new (void);
GtkWidget *mesh_icon_theme_selection_widget_preview (GdkPaintable *const *samples, gsize count);

typedef enum
{
  MESH_THEME_ACCENT_THEME,
  MESH_THEME_ACCENT_SYSTEM,
  MESH_THEME_ACCENT_CUSTOM,
} MeshThemeAccentSource;
typedef void (*MeshThemeChoiceChanged) (GtkWidget *, const gchar *, MeshThemeAccentSource, const GdkRGBA *, gpointer);
typedef void (*MeshThemeCustomAccentRequested) (GtkWidget *, const GdkRGBA *, const GdkRGBA *, gpointer);
GtkWidget *mesh_theme_selection_widget_new (void);
void mesh_theme_selection_widget_set_entries (GtkWidget *widget, const MeshThemeRowSpec *entries, gsize length);
void mesh_theme_selection_widget_set_choice (GtkWidget *widget, const gchar *id, MeshThemeAccentSource source, const GdkRGBA *theme, const GdkRGBA *system, const GdkRGBA *custom);
void mesh_theme_selection_widget_commit_custom (GtkWidget *widget, const GdkRGBA *color);
void mesh_theme_selection_widget_set_callbacks (GtkWidget *widget, MeshThemeChoiceChanged changed, MeshThemeCustomAccentRequested custom, MeshThemeRowMenu menu, gpointer data);

GtkWidget *mesh_wide_bar_new (void);
GtkWidget *mesh_wide_bar_add_action (GtkWidget *bar, const gchar *label, const gchar *icon_name, const gchar *tooltip, const gchar *detailed_action, gboolean toggle, GMenuModel *menu);
void mesh_wide_bar_add_separator (GtkWidget *bar);
void mesh_wide_bar_insert_spacer (GtkWidget *bar, GtkWidget *before);
GMenuModel *mesh_wide_bar_create_context_menu (GtkWidget *bar);

typedef struct
{
  MeshColor window, window_text, outline, title;
  MeshColor base, text, highlight, highlighted_text;
  MeshColor button, button_text, link;
} MeshThemePreviewPalette;

GtkWidget *mesh_theme_preview_new (const MeshThemePreviewPalette *palette);
void mesh_theme_preview_set_palette (GtkWidget *widget, const MeshThemePreviewPalette *palette);
GtkWidget *mesh_theme_sample_widget_new (void);
void mesh_theme_sample_widget_set_palette (GtkWidget *widget, const MeshThemePreviewPalette *palette, const MeshColor *tooltip_background, const MeshColor *tooltip_text);

G_END_DECLS
