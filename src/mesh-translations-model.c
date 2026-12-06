#include "mesh-translations-model.h"
#include "BuildConfig.h"

#include <string.h>

#include "mesh-file-system.h"
#include "mesh-json.h"
#include "mesh-strings.h"

#ifdef MESH_TRANSLATION_HTTP
#include "mesh-download.h"
#include "mesh-net-job.h"
#endif

struct _MeshLanguage
{
  GObject parent;
  gchar *key;
  gchar *path;
  gchar *file;
  gchar *sha1;
  guint64 size;
  guint64 translated;
  guint64 fuzzy;
  guint64 untranslated;
};

G_DEFINE_TYPE (MeshLanguage, mesh_language, G_TYPE_OBJECT)

static void
mesh_language_finalize (GObject *object)
{
  MeshLanguage *language = MESH_LANGUAGE (object);
  g_free (language->key);
  g_free (language->path);
  g_free (language->file);
  g_free (language->sha1);
  G_OBJECT_CLASS (mesh_language_parent_class)->finalize (object);
}
static void
mesh_language_class_init (MeshLanguageClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = mesh_language_finalize;
}
static void
mesh_language_init (MeshLanguage *language)
{
  (void) language;
}

const gchar *
mesh_language_key (MeshLanguage *language)
{
  return language->key;
}
gboolean
mesh_language_available (MeshLanguage *language)
{
  return language->path || g_str_equal (language->key, MESH_DEFAULT_LANGUAGE);
}

const gchar *
mesh_language_name (MeshLanguage *language)
{
  static const struct
  {
    const gchar *code;
    const gchar *name;
  } names[] = {
    { "ar", "العربية" },
    { "be", "беларуская" },
    { "bg", "български" },
    { "ca", "català" },
    { "cs", "čeština" },
    { "cy", "Cymraeg" },
    { "da", "dansk" },
    { "de", "Deutsch" },
    { "de_CH", "Deutsch (Schweiz)" },
    { "el", "Ελληνικά" },
    { "en", "English" },
    { "en_US", "English (United States)" },
    { "en_GB", "English (United Kingdom)" },
    { "eo", "esperanto" },
    { "es", "español" },
    { "es_UY", "español de Latinoamérica" },
    { "et", "eesti" },
    { "fa", "فارسی" },
    { "fi", "suomi" },
    { "fr", "français" },
    { "gl", "galego" },
    { "he", "עברית" },
    { "hu", "magyar" },
    { "hy", "հայերեն" },
    { "id", "Bahasa Indonesia" },
    { "is", "íslenska" },
    { "it", "italiano" },
    { "ja", "日本語" },
    { "ja_KANJI", "日本語 (漢字)" },
    { "jv", "Jawa" },
    { "ka", "ქართული" },
    { "kn", "ಕನ್ನಡ" },
    { "ko", "한국어" },
    { "lb", "Lëtzebuergesch" },
    { "lt", "lietuvių" },
    { "lv", "latviešu" },
    { "mk", "македонски" },
    { "mn", "монгол" },
    { "ms", "Bahasa Melayu" },
    { "nb", "norsk bokmål" },
    { "nl", "Nederlands" },
    { "nn", "norsk nynorsk" },
    { "pl", "polski" },
    { "pt", "português" },
    { "pt_PT", "português (Portugal)" },
    { "pt_BR", "português (Brasil)" },
    { "ro", "română" },
    { "ru", "русский" },
    { "si", "සිංහල" },
    { "sk", "slovenčina" },
    { "sl", "slovenščina" },
    { "sr", "српски" },
    { "sv", "svenska" },
    { "th", "ไทย" },
    { "tr", "Türkçe" },
    { "uk", "українська" },
    { "vi", "Tiếng Việt" },
    { "zh", "简体中文" },
    { "zh_TW", "繁體中文" },
  };
  for (guint i = 0; i < G_N_ELEMENTS (names); ++i)
    if (g_str_equal (language->key, names[i].code))
      return names[i].name;
  return language->key;
}

static guint64
total (MeshLanguage *language)
{
  return language->translated + language->fuzzy + language->untranslated;
}

gdouble
mesh_language_completeness (MeshLanguage *language)
{
  const guint64 count = total (language);
  return count ? 100.0 * language->translated / count : g_str_equal (language->key, MESH_DEFAULT_LANGUAGE) ? 100.0
                                                                                                           : 0.0;
}

gchar *
mesh_language_tooltip (MeshLanguage *language)
{
  g_autofree gchar *translated = g_strdup_printf ("%" G_GUINT64_FORMAT, language->translated);
  g_autofree gchar *fuzzy = g_strdup_printf ("%" G_GUINT64_FORMAT, language->fuzzy);
  g_autofree gchar *count = g_strdup_printf ("%" G_GUINT64_FORMAT, total (language));
  const gchar *arguments[] = { language->key, translated, fuzzy, count, NULL };
  return mesh_tr_format ("TranslationsModel|", "%1:\n%2 translated\n%3 fuzzy\n%4 total", arguments);
}

struct _MeshTranslationsModel
{
  GObject parent;
  GListStore *items;
  GFileMonitor *monitor;
  MeshSettings *settings;
  gchar *directory;
  gchar *bundled_directory;
  gchar *selected;
  gchar *loaded_identity;
  gboolean updating;
};

static guint changed_signal;
G_DEFINE_TYPE (MeshTranslationsModel, mesh_translations_model, G_TYPE_OBJECT)

static void
mesh_translations_model_dispose (GObject *object)
{
  MeshTranslationsModel *model = MESH_TRANSLATIONS_MODEL (object);
  if (model->monitor)
    g_file_monitor_cancel (model->monitor);
  g_clear_object (&model->monitor);
  g_clear_object (&model->items);
  g_clear_object (&model->settings);
  G_OBJECT_CLASS (mesh_translations_model_parent_class)->dispose (object);
}

static void
mesh_translations_model_finalize (GObject *object)
{
  MeshTranslationsModel *model = MESH_TRANSLATIONS_MODEL (object);
  g_free (model->directory);
  g_free (model->bundled_directory);
  g_free (model->selected);
  g_free (model->loaded_identity);
  G_OBJECT_CLASS (mesh_translations_model_parent_class)->finalize (object);
}

static void
mesh_translations_model_class_init (MeshTranslationsModelClass *klass)
{
  GObjectClass *object = G_OBJECT_CLASS (klass);
  object->dispose = mesh_translations_model_dispose;
  object->finalize = mesh_translations_model_finalize;
  changed_signal = g_signal_new ("language-changed", G_TYPE_FROM_CLASS (klass), G_SIGNAL_RUN_LAST,
                                 0, NULL, NULL, NULL, G_TYPE_NONE, 1, G_TYPE_STRING);
}
static void
mesh_translations_model_init (MeshTranslationsModel *model)
{
  model->items = g_list_store_new (MESH_TYPE_LANGUAGE);
}

static MeshLanguage *
add_language (GHashTable *languages, const gchar *key)
{
  MeshLanguage *language = g_hash_table_lookup (languages, key);
  if (!language)
    {
      language = g_object_new (MESH_TYPE_LANGUAGE, NULL);
      language->key = g_strdup (key);
      g_hash_table_insert (languages, language->key, language);
    }
  return language;
}

static gboolean
valid_key (const gchar *key)
{
  return key && g_ascii_isalpha (*key) && strlen (key) <= 32 &&
         strspn (key, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-") == strlen (key);
}

static gchar *
normalize_key (const gchar *key)
{
  if (!valid_key (key))
    return g_strdup (MESH_DEFAULT_LANGUAGE);
  gchar *normalized = g_strdup (key);
  g_strdelimit (normalized, "-", '_');
  return normalized;
}

static guint64
stat_value (JsonObject *entry, const gchar *key)
{
  gint64 value = 0;
  mesh_json_require_integer (json_object_get_member (entry, key), key, 0, G_MAXUINT32, &value, NULL);
  return value;
}

static gboolean
parse_index (GBytes *bytes, GHashTable *languages, GError **error)
{
  g_autoptr (JsonNode) document = mesh_json_parse (bytes, TRUE, error);
  if (!document)
    return FALSE;
  JsonObject *root = mesh_json_require_object (document, "Translation index", error);
  if (!root)
    return FALSE;
  const gchar *type = mesh_json_require_string (json_object_get_member (root, "file_type"), "file_type", error);
  if (!type)
    return FALSE;
  gint64 version;
  if (!g_str_equal (type, "MMC-TRANSLATION-INDEX"))
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Unknown translation index format");
      return FALSE;
    }
  if (!mesh_json_require_integer (json_object_get_member (root, "version"), "version", 3, 3, &version, error))
    return FALSE;
  JsonObject *records = mesh_json_require_object (json_object_get_member (root, "languages"), "languages", error);
  if (!records)
    return FALSE;
  JsonObjectIter iter;
  json_object_iter_init (&iter, records);
  const gchar *key;
  JsonNode *node;
  while (json_object_iter_next (&iter, &key, &node))
    {
      if (!valid_key (key) || g_str_equal (key, MESH_DEFAULT_LANGUAGE))
        continue;
      JsonObject *entry = mesh_json_require_object (node, key, error);
      if (!entry)
        return FALSE;
      guint64 translated = stat_value (entry, "translated");
      guint64 fuzzy = stat_value (entry, "fuzzy");
      guint64 untranslated = stat_value (entry, "untranslated");
      if (!translated && (fuzzy || untranslated))
        continue;
      const gchar *filename = mesh_json_require_string (json_object_get_member (entry, "file"), "file", error);
      if (!filename)
        return FALSE;
      const gchar *sha1 = mesh_json_require_string (json_object_get_member (entry, "sha1"), "sha1", error);
      if (!sha1)
        return FALSE;
      g_autofree gchar *name = g_strconcat (sha1, ".po", NULL);
      if (strlen (sha1) != 40 || strspn (sha1, "0123456789abcdef") != 40 || !g_str_equal (filename, name))
        {
          g_set_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Invalid catalog name or checksum for %s", key);
          return FALSE;
        }
      gint64 size;
      if (!mesh_json_require_integer (json_object_get_member (entry, "size"), "size", 1, 8 * 1024 * 1024, &size, error))
        return FALSE;
      g_autofree gchar *normalized = normalize_key (key);
      MeshLanguage *language = add_language (languages, normalized);
      if (language->file)
        {
          g_set_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Duplicate locale %s", key);
          return FALSE;
        }
      language->file = g_strdup (filename);
      language->sha1 = g_strdup (sha1);
      language->size = size;
      language->translated = translated;
      language->fuzzy = fuzzy;
      language->untranslated = untranslated;
    }
  return TRUE;
}

static void
scan_directory (GHashTable *languages, const gchar *directory, gboolean cached)
{
  if (!directory)
    return;
  g_autoptr (GDir) files = g_dir_open (directory, 0, NULL);
  const gchar *filename;
  while (files && (filename = g_dir_read_name (files)))
    {
      if (!g_str_has_suffix (filename, ".po"))
        continue;
      const gboolean has_prefix = g_str_has_prefix (filename, "mmc_");
      if (cached != has_prefix)
        continue;
      const gchar *base = filename + (cached ? 4 : 0);
      g_autofree gchar *key = g_strndup (base, strlen (base) - 3);
      if (!valid_key (key))
        continue;
      if (g_str_equal (key, "en"))
        mesh_strings_set (&key, "en_GB");
      else if (g_str_equal (key, "pt"))
        mesh_strings_set (&key, "pt_PT");
      g_autofree gchar *normalized = normalize_key (key);
      g_autofree gchar *path = g_build_filename (directory, filename, NULL);
      if (g_file_test (path, G_FILE_TEST_IS_REGULAR))
        mesh_strings_set (&add_language (languages, normalized)->path, path);
    }
}

static gint
compare_languages (gconstpointer a, gconstpointer b)
{
  const MeshLanguage *left = *(MeshLanguage *const *) a;
  const MeshLanguage *right = *(MeshLanguage *const *) b;
  return g_strcmp0 (left->key, right->key);
}

static gboolean
same_row (MeshLanguage *left, MeshLanguage *right)
{
  return g_str_equal (left->key, right->key) && g_strcmp0 (left->path, right->path) == 0 &&
         g_strcmp0 (left->file, right->file) == 0 && left->size == right->size &&
         left->translated == right->translated && left->fuzzy == right->fuzzy &&
         left->untranslated == right->untranslated;
}

GListModel *
mesh_translations_items (MeshTranslationsModel *model)
{
  return G_LIST_MODEL (model->items);
}

static gint
find_position (MeshTranslationsModel *model, const gchar *key)
{
  const guint count = g_list_model_get_n_items (mesh_translations_items (model));
  for (guint i = 0; i < count; ++i)
    {
      g_autoptr (MeshLanguage) language = g_list_model_get_item (mesh_translations_items (model), i);
      if (g_strcmp0 (key, language->key) == 0)
        return i;
    }
  return -1;
}

static gchar *
resolve_key (MeshTranslationsModel *model, const gchar *key)
{
  gchar *normalized = normalize_key (key);
  if (find_position (model, normalized) >= 0)
    return normalized;
  gchar *separator = strchr (normalized, '_');
  if (separator)
    {
      *separator = 0;
      if (find_position (model, normalized) < 0)
        *separator = '_';
    }
  return normalized;
}

MeshLanguage *
mesh_translations_find (MeshTranslationsModel *model, const gchar *key)
{
  g_autofree gchar *normalized = resolve_key (model, key);
  const gint position = find_position (model, normalized);
  return position < 0 ? NULL : g_list_model_get_item (mesh_translations_items (model), position);
}

const gchar *
mesh_translations_selected (MeshTranslationsModel *model)
{
  return model->selected ? model->selected : MESH_DEFAULT_LANGUAGE;
}
gint
mesh_translations_selected_index (MeshTranslationsModel *model)
{
  return find_position (model, mesh_translations_selected (model));
}

static gboolean
select_catalog (MeshTranslationsModel *model, const gchar *key, GError **error)
{
  g_autofree gchar *normalized = resolve_key (model, key);
  g_autoptr (MeshLanguage) language = mesh_translations_find (model, normalized);
  const gboolean english = g_str_equal (normalized, MESH_DEFAULT_LANGUAGE);
  g_autofree gchar *identity = NULL;
  g_autoptr (MeshPoCatalog) catalog = NULL;
  if (!english && language && language->path)
    {
      g_autoptr (GFile) file = g_file_new_for_path (language->path);
      g_autoptr (GFileInfo) info = g_file_query_info (file, "etag::value,time::modified,time::modified-usec,standard::size", G_FILE_QUERY_INFO_NONE, NULL, NULL);
      if (info)
        {
          const gchar *etag = g_file_info_get_etag (info);
          identity = g_strdup_printf ("%s:%s:%" G_GUINT64_FORMAT ".%u:%" G_GOFFSET_FORMAT, language->path,
                                      etag ? etag : "", g_file_info_get_attribute_uint64 (info, G_FILE_ATTRIBUTE_TIME_MODIFIED),
                                      g_file_info_get_attribute_uint32 (info, G_FILE_ATTRIBUTE_TIME_MODIFIED_USEC), g_file_info_get_size (info));
        }
      if (identity && g_strcmp0 (identity, model->loaded_identity) == 0 && g_strcmp0 (normalized, model->selected) == 0)
        return TRUE;
      catalog = mesh_po_catalog_read (language->path, error);
      if (!catalog)
        g_clear_pointer (&identity, g_free);
    }
  else if (!english)
    g_set_error (error, G_IO_ERROR, G_IO_ERROR_NOT_FOUND, "The %s translation is not installed", normalized);

  const gboolean changed = mesh_strings_set (&model->selected, normalized);
  const gboolean content_changed = mesh_strings_set (&model->loaded_identity, identity);
  if (changed || content_changed || english)
    {
      mesh_translation_set_active (catalog);
      if (changed || content_changed)
        g_signal_emit (model, changed_signal, 0, model->selected);
    }
  return english || catalog != NULL;
}

gboolean
mesh_translations_select (MeshTranslationsModel *model, const gchar *key, GError **error)
{
  g_autofree gchar *normalized = resolve_key (model, key);
  if (model->settings && mesh_settings_contains (model->settings, "Language") &&
      !mesh_settings_set (model->settings, "Language", g_variant_new_string (normalized), error))
    return FALSE;
  return select_catalog (model, normalized, error);
}

gboolean
mesh_translations_reload (MeshTranslationsModel *model, GError **error)
{
  g_autoptr (GHashTable) languages = g_hash_table_new_full (g_str_hash, g_str_equal, NULL, g_object_unref);
  g_autofree gchar *index = g_build_filename (model->directory, MESH_TRANSLATION_INDEX, NULL);
  g_autoptr (GBytes) bytes = mesh_fs_read (index, NULL);
  g_autoptr (GError) index_error = NULL;
  if (bytes && !parse_index (bytes, languages, &index_error))
    {
      g_debug ("Ignoring the saved translation index: %s", index_error->message);
      g_hash_table_remove_all (languages);
    }
  add_language (languages, MESH_DEFAULT_LANGUAGE);
  scan_directory (languages, model->bundled_directory, FALSE);
  scan_directory (languages, model->directory, TRUE);
  scan_directory (languages, model->directory, FALSE);

  g_autoptr (GPtrArray) ordered = g_ptr_array_new ();
  GHashTableIter it;
  gpointer entry;
  g_hash_table_iter_init (&it, languages);
  while (g_hash_table_iter_next (&it, NULL, &entry))
    {
      MeshLanguage *language = entry;
      if (language->path && !total (language))
        {
          g_autoptr (GFile) file = g_file_new_for_path (language->path);
          g_autoptr (GBytes) po = mesh_fs_read_limited (file, 8 * 1024 * 1024, NULL, NULL);
          g_autoptr (MeshPoCatalog) catalog = po ? mesh_po_catalog_parse (po, NULL) : NULL;
          if (catalog)
            {
              MeshPoStatistics stats = mesh_po_catalog_statistics (catalog);
              language->translated = stats.translated;
              language->fuzzy = stats.fuzzy;
              language->untranslated = stats.untranslated;
            }
        }
      g_ptr_array_add (ordered, language);
    }
  g_ptr_array_sort (ordered, compare_languages);
  const guint old_count = g_list_model_get_n_items (mesh_translations_items (model));
  guint lead = 0, tail = 0;
  while (lead < MIN (old_count, ordered->len))
    {
      g_autoptr (MeshLanguage) old = g_list_model_get_item (mesh_translations_items (model), lead);
      if (!same_row (old, ordered->pdata[lead]))
        break;
      ++lead;
    }
  while (tail < MIN (old_count, ordered->len) - lead)
    {
      g_autoptr (MeshLanguage) old = g_list_model_get_item (mesh_translations_items (model), old_count - tail - 1);
      if (!same_row (old, ordered->pdata[ordered->len - tail - 1]))
        break;
      ++tail;
    }
  if (lead + tail != old_count || lead + tail != ordered->len)
    g_list_store_splice (model->items, lead, old_count - lead - tail, ordered->pdata + lead, ordered->len - lead - tail);
  if (!model->selected)
    return TRUE;
  return select_catalog (model, model->selected, error);
}

static void
files_changed (GFileMonitor *monitor, GFile *file, GFile *other, GFileMonitorEvent event, MeshTranslationsModel *model)
{
  (void) monitor;
  (void) file;
  (void) other;
  if (event != G_FILE_MONITOR_EVENT_CHANGED)
    mesh_translations_reload (model, NULL);
}

static void
language_changed (MeshSettings *settings, MeshSetting *setting, GVariant *value, MeshTranslationsModel *model)
{
  (void) settings;
  if (g_str_equal (mesh_setting_id (setting), "Language") && value && g_variant_is_of_type (value, G_VARIANT_TYPE_STRING))
    select_catalog (model, g_variant_get_string (value, NULL), NULL);
}

static void
language_reset (MeshSettings *settings, MeshSetting *setting, MeshTranslationsModel *model)
{
  g_autoptr (GVariant) value = mesh_settings_get (settings, mesh_setting_id (setting));
  language_changed (settings, setting, value, model);
}

MeshTranslationsModel *
mesh_translations_model_new (const gchar *directory, const gchar *bundled_directory, MeshSettings *settings, GError **error)
{
  if (!mesh_fs_ensure_directory (directory, error))
    return NULL;
  MeshTranslationsModel *model = g_object_new (MESH_TYPE_TRANSLATIONS_MODEL, NULL);
  model->directory = g_canonicalize_filename (directory, NULL);
#ifdef MESH_LOCALE_DIR
  if (!bundled_directory)
    bundled_directory = MESH_LOCALE_DIR;
#endif
  model->bundled_directory = bundled_directory ? g_canonicalize_filename (bundled_directory, NULL) : NULL;
  model->settings = settings ? g_object_ref (settings) : NULL;
  g_autoptr (GFile) root = g_file_new_for_path (model->directory);
  model->monitor = g_file_monitor_directory (root, G_FILE_MONITOR_WATCH_MOVES, NULL, NULL);
  if (model->monitor)
    g_signal_connect_object (model->monitor, "changed", G_CALLBACK (files_changed), model, G_CONNECT_DEFAULT);
  mesh_translations_reload (model, NULL);
  g_autoptr (GVariant) preferred = settings ? mesh_settings_get (settings, "Language") : NULL;
  select_catalog (model, preferred && g_variant_is_of_type (preferred, G_VARIANT_TYPE_STRING) ? g_variant_get_string (preferred, NULL) : MESH_DEFAULT_LANGUAGE, NULL);
  if (settings)
    {
      g_signal_connect_object (settings, "setting-changed", G_CALLBACK (language_changed), model, G_CONNECT_DEFAULT);
      g_signal_connect_object (settings, "setting-reset", G_CALLBACK (language_reset), model, G_CONNECT_DEFAULT);
    }
  return model;
}

#ifdef MESH_TRANSLATION_HTTP
typedef struct
{
  SoupSession *session;
  MeshHttpCache *cache;
  MeshCacheEntry *index;
  gchar *base;
  gchar *key;
  gchar *hash;
  guint64 size;
} TranslationUpdate;

static void
update_free (gpointer data)
{
  TranslationUpdate *update = data;
  g_object_unref (update->session);
  g_clear_object (&update->cache);
  g_clear_pointer (&update->index, mesh_cache_entry_unref);
  g_free (update->base);
  g_free (update->key);
  g_free (update->hash);
  g_free (update);
}

static void
update_complete (GTask *task, GError *error)
{
  MeshTranslationsModel *model = g_task_get_source_object (task);
  model->updating = FALSE;
  if (error)
    g_task_return_error (task, error);
  else
    g_task_return_boolean (task, TRUE);
}

static gboolean
install_translation (GTask *task, GBytes *contents, GError **error)
{
  MeshTranslationsModel *model = g_task_get_source_object (task);
  TranslationUpdate *update = g_task_get_task_data (task);
  if (!contents || g_bytes_get_size (contents) != update->size)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Translation size does not match its index");
      return FALSE;
    }
  g_autofree gchar *digest = g_compute_checksum_for_bytes (G_CHECKSUM_SHA1, contents);
  if (!g_str_equal (digest, update->hash))
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Translation checksum does not match its index");
      return FALSE;
    }
  g_autoptr (MeshPoCatalog) catalog = mesh_po_catalog_parse (contents, error);
  if (!catalog)
    return FALSE;
  g_autofree gchar *filename = g_strconcat ("mmc_", update->key, ".po", NULL);
  g_autofree gchar *path = g_build_filename (model->directory, filename, NULL);
  if (g_cancellable_set_error_if_cancelled (g_task_get_cancellable (task), error) || !mesh_fs_write (path, contents, error))
    return FALSE;
  mesh_translations_reload (model, NULL);
  return TRUE;
}

static void
translation_downloaded (GObject *source, GAsyncResult *response, gpointer data)
{
  (void) source;
  g_autoptr (GTask) task = data;
  g_autoptr (GError) error = NULL;
  g_autoptr (GPtrArray) results = mesh_net_job_run_finish (response, NULL, &error);
  if (results)
    install_translation (task, ((MeshNetResponse *) results->pdata[0])->body, &error);
  update_complete (task, g_steal_pointer (&error));
}

static void
fetch_language (GTask *task, const gchar *key, gboolean required)
{
  MeshTranslationsModel *model = g_task_get_source_object (task);
  TranslationUpdate *update = g_task_get_task_data (task);
  if (g_str_equal (key, MESH_DEFAULT_LANGUAGE))
    {
      update_complete (task, NULL);
      return;
    }
  g_autoptr (MeshLanguage) language = mesh_translations_find (model, key);
  if (!language || !language->file)
    {
      update_complete (task, required ? g_error_new (G_IO_ERROR, G_IO_ERROR_NOT_FOUND, "No published translation for %s", key) : NULL);
      return;
    }
  if (language->path)
    {
      g_autoptr (GFile) file = g_file_new_for_path (language->path);
      g_autoptr (GFileInfo) info = g_file_query_info (file, G_FILE_ATTRIBUTE_STANDARD_SIZE, G_FILE_QUERY_INFO_NONE, NULL, NULL);
      if (info && g_file_info_get_size (info) == (goffset) language->size)
        {
          g_autoptr (GBytes) bytes = mesh_fs_read (language->path, NULL);
          g_autofree gchar *digest = bytes ? g_compute_checksum_for_bytes (G_CHECKSUM_SHA1, bytes) : NULL;
          if (g_strcmp0 (digest, language->sha1) == 0)
            {
              update_complete (task, NULL);
              return;
            }
        }
    }
  mesh_strings_set (&update->key, language->key);
  update->hash = g_strdup (language->sha1);
  update->size = language->size;
  g_autofree gchar *uri = g_strconcat (update->base, language->file, NULL);
  const MeshDownloadOptions options = { .uri = uri, .flags = MESH_DOWNLOAD_NO_MIRRORS, .validation = { .has_maximum_size = TRUE, .maximum_size = language->size, .algorithm = G_CHECKSUM_SHA1, .expected_digest = language->sha1 } };
  g_autoptr (GPtrArray) actions = g_ptr_array_new_with_free_func (g_object_unref);
  g_ptr_array_add (actions, mesh_download_new (update->session, &options));
  mesh_net_job_run_async ("Translation download", actions, g_task_get_cancellable (task),
                          NULL, NULL, translation_downloaded, g_object_ref (task));
}

static void
index_downloaded (GObject *source, GAsyncResult *response, gpointer data)
{
  (void) source;
  g_autoptr (GTask) task = data;
  MeshTranslationsModel *model = g_task_get_source_object (task);
  TranslationUpdate *update = g_task_get_task_data (task);
  g_autoptr (GError) error = NULL;
  g_autoptr (GPtrArray) results = mesh_net_job_run_finish (response, NULL, &error);
  g_autoptr (GBytes) bytes = NULL;
  if (results)
    {
      MeshNetResponse *result = results->pdata[0];
      bytes = update->index ? mesh_fs_read (mesh_cache_entry_path (update->index), &error) : result->body ? g_bytes_ref (result->body)
                                                                                                          : NULL;
    }
  g_autoptr (GHashTable) languages = g_hash_table_new_full (g_str_hash, g_str_equal, NULL, g_object_unref);
  g_autofree gchar *path = g_build_filename (model->directory, MESH_TRANSLATION_INDEX, NULL);
  if (!bytes || !parse_index (bytes, languages, &error) ||
      g_cancellable_set_error_if_cancelled (g_task_get_cancellable (task), &error) || !mesh_fs_write (path, bytes, &error))
    {
      update_complete (task, error ? g_steal_pointer (&error) : g_error_new_literal (G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Translation index response is empty"));
      return;
    }
  mesh_translations_reload (model, NULL);
  fetch_language (task, mesh_translations_selected (model), FALSE);
}
#endif

void
mesh_translations_update_async (MeshTranslationsModel *model, SoupSession *session, MeshHttpCache *cache, const gchar *base_uri, const gchar *key, GCancellable *cancellable, GAsyncReadyCallback callback, gpointer data)
{
  g_autoptr (GTask) task = g_task_new (model, cancellable, callback, data);
  g_task_set_source_tag (task, mesh_translations_update_async);
  if (g_task_return_error_if_cancelled (task))
    return;
#ifdef MESH_TRANSLATION_HTTP
  if (model->updating)
    {
      g_task_return_new_error (task, G_IO_ERROR, G_IO_ERROR_PENDING, "A translation download is already running");
      return;
    }
  if (!base_uri)
    base_uri = mesh_build_config.translations_base_url;
  g_autoptr (GUri) parsed = g_uri_parse (base_uri, G_URI_FLAGS_NONE, NULL);
  if (!session || !parsed || g_strcmp0 (g_uri_get_scheme (parsed), "https") != 0 ||
      !g_uri_get_host (parsed) || !*g_uri_get_host (parsed) || g_uri_get_userinfo (parsed) ||
      g_uri_get_query (parsed) || g_uri_get_fragment (parsed))
    {
      g_task_return_new_error (task, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, "Invalid translation service URL");
      return;
    }
  TranslationUpdate *update = g_new0 (TranslationUpdate, 1);
  update->session = g_object_ref (session);
  update->cache = cache ? g_object_ref (cache) : NULL;
  update->base = g_str_has_suffix (base_uri, "/") ? g_strdup (base_uri) : g_strconcat (base_uri, "/", NULL);
  g_task_set_task_data (task, update, update_free);
  model->updating = TRUE;
  if (key)
    {
      g_autofree gchar *normalized = normalize_key (key);
      fetch_language (task, normalized, TRUE);
      return;
    }

  if (cache && mesh_http_cache_base_path (cache, "translations"))
    {
      update->index = mesh_http_cache_resolve (cache, "translations", "remote-index-v3.json", NULL);
      if (update->index)
        mesh_cache_entry_set_stale (update->index, TRUE);
    }
  g_autofree gchar *uri = g_strconcat (update->base, MESH_TRANSLATION_INDEX, NULL);
  const MeshDownloadOptions options = { .uri = uri, .flags = MESH_DOWNLOAD_NO_MIRRORS, .cache = update->index ? cache : NULL, .entry = update->index, .validation = { .has_maximum_size = TRUE, .maximum_size = 1024 * 1024 } };
  g_autoptr (GPtrArray) actions = g_ptr_array_new_with_free_func (g_object_unref);
  g_ptr_array_add (actions, mesh_download_new (session, &options));
  mesh_net_job_run_async ("Translation index", actions, cancellable, NULL, NULL, index_downloaded, g_object_ref (task));
#else
  (void) session;
  (void) cache;
  (void) base_uri;
  (void) key;
  g_task_return_new_error (task, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED, "Translation downloads require libsoup");
#endif
}

gboolean
mesh_translations_update_finish (MeshTranslationsModel *model, GAsyncResult *result, GError **error)
{
  g_return_val_if_fail (g_task_is_valid (result, model), FALSE);
  return g_task_propagate_boolean (G_TASK (result), error);
}
