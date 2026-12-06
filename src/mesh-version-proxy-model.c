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

#include "mesh-version-proxy-model.h"
#include "mesh-version-compare.h"

#include "mesh-i18n.h"

struct _MeshVersionProxy
{
  GObject parent;
  GtkCustomFilter *filter;
  GtkCustomSorter *sorter;
  GtkFilterListModel *filtered;
  GtkSortListModel *sorted;
  MeshFilter *filters[MESH_VERSION_FIELD_COUNT];
  MeshVersionField columns[MESH_VERSION_FIELD_COUNT];
  guint columns_count;
  guint64 fields;
  MeshVersionFieldFunc get_field;
  MeshVersionCompareFunc compare;
  gpointer data;
  GDestroyNotify destroy;
  gchar *current;
};

G_DEFINE_TYPE (MeshVersionProxy, mesh_version_proxy, G_TYPE_OBJECT)

static guint presentation_changed;

static gboolean
has_field (MeshVersionProxy *proxy, MeshVersionField field)
{
  return (proxy->fields & MESH_VERSION_FIELD_MASK (field)) != 0;
}

static GVariant *
version_field (MeshVersionProxy *proxy, MeshBaseVersion *version, MeshVersionField field)
{
  GVariant *custom = proxy->get_field ? proxy->get_field (version, field, proxy->data) : NULL;
  if (custom)
    return g_variant_take_ref (custom);
  const gchar *text = NULL;
  switch (field)
    {
    case MESH_VERSION_NAME:
      text = mesh_base_version_name (version);
      break;
    case MESH_VERSION_ID:
      text = mesh_base_version_descriptor (version);
      break;
    case MESH_VERSION_TYPE:
      text = mesh_base_version_type_name (version);
      break;
    default:
      break;
    }
  return text ? g_variant_ref_sink (g_variant_new_string (text)) : NULL;
}

static gchar *
format_field (MeshVersionProxy *proxy, MeshBaseVersion *version, MeshVersionField field)
{
  g_autoptr (GVariant) value = version_field (proxy, version, field);
  if (!value)
    return g_strdup ("");
  if (g_variant_is_of_type (value, G_VARIANT_TYPE_STRING))
    return g_variant_dup_string (value, NULL);
  if (field == MESH_VERSION_TIME && g_variant_is_of_type (value, G_VARIANT_TYPE_INT64))
    {
      g_autoptr (GDateTime) date = g_date_time_new_from_unix_local (g_variant_get_int64 (value));
      return date ? g_date_time_format (date, "%x") : g_strdup ("");
    }
  return g_variant_print (value, FALSE);
}

static gboolean
row_matches (gpointer item, gpointer data)
{
  MeshVersionProxy *proxy = data;
  for (guint i = 0; i < MESH_VERSION_FIELD_COUNT; ++i)
    {
      if (!proxy->filters[i])
        continue;
      g_autofree gchar *text = format_field (proxy, item, i);
      if (!mesh_filter_accepts (proxy->filters[i], text))
        return FALSE;
    }
  return TRUE;
}

static gint
row_compare (gconstpointer first, gconstpointer second, gpointer data)
{
  MeshVersionProxy *proxy = data;
  MeshBaseVersion *left = MESH_BASE_VERSION ((gpointer) first);
  MeshBaseVersion *right = MESH_BASE_VERSION ((gpointer) second);
  const gint result = proxy->compare ? proxy->compare (right, left, proxy->data) : mesh_version_compare (mesh_base_version_name (right), mesh_base_version_name (left));
  return (result > 0) - (result < 0);
}

static void
proxy_dispose (GObject *object)
{
  MeshVersionProxy *proxy = MESH_VERSION_PROXY (object);
  if (proxy->filter)
    gtk_custom_filter_set_filter_func (proxy->filter, NULL, NULL, NULL);
  if (proxy->sorter)
    gtk_custom_sorter_set_sort_func (proxy->sorter, NULL, NULL, NULL);
  g_clear_object (&proxy->sorted);
  g_clear_object (&proxy->filtered);
  g_clear_object (&proxy->filter);
  g_clear_object (&proxy->sorter);
  G_OBJECT_CLASS (mesh_version_proxy_parent_class)->dispose (object);
}

static void
proxy_finalize (GObject *object)
{
  MeshVersionProxy *proxy = MESH_VERSION_PROXY (object);
  for (guint i = 0; i < MESH_VERSION_FIELD_COUNT; ++i)
    mesh_filter_free (proxy->filters[i]);
  if (proxy->destroy)
    proxy->destroy (proxy->data);
  g_free (proxy->current);
  G_OBJECT_CLASS (mesh_version_proxy_parent_class)->finalize (object);
}

static void
mesh_version_proxy_class_init (MeshVersionProxyClass *klass)
{
  G_OBJECT_CLASS (klass)->dispose = proxy_dispose;
  G_OBJECT_CLASS (klass)->finalize = proxy_finalize;
  presentation_changed = g_signal_new ("presentation-changed", G_TYPE_FROM_CLASS (klass), G_SIGNAL_RUN_LAST,
                                       0, NULL, NULL, NULL, G_TYPE_NONE, 0);
}

static void
mesh_version_proxy_init (MeshVersionProxy *proxy)
{
  proxy->filter = gtk_custom_filter_new (row_matches, proxy, NULL);
  proxy->sorter = gtk_custom_sorter_new (row_compare, proxy, NULL);
  proxy->filtered = gtk_filter_list_model_new (NULL, GTK_FILTER (g_object_ref (proxy->filter)));
  proxy->sorted = gtk_sort_list_model_new (G_LIST_MODEL (g_object_ref (proxy->filtered)), GTK_SORTER (g_object_ref (proxy->sorter)));
}

MeshVersionProxy *
mesh_version_proxy_new (guint64 fields, MeshVersionFieldFunc get_field, MeshVersionCompareFunc compare, gpointer data, GDestroyNotify destroy)
{
  MeshVersionProxy *proxy = g_object_new (MESH_TYPE_VERSION_PROXY, NULL);
  proxy->fields = fields;
  proxy->get_field = get_field;
  proxy->compare = compare;
  proxy->data = data;
  proxy->destroy = destroy;
  const MeshVersionField order[] = { MESH_VERSION_NAME, MESH_VERSION_ARCHITECTURE, MESH_VERSION_PATH,
                                     MESH_VERSION_TIME, MESH_VERSION_BRANCH, MESH_VERSION_TYPE };
  for (guint i = 0; i < G_N_ELEMENTS (order); ++i)
    if (has_field (proxy, order[i]))
      proxy->columns[proxy->columns_count++] = order[i];
  return proxy;
}

void
mesh_version_proxy_set_source (MeshVersionProxy *proxy, GListModel *source)
{
  g_return_if_fail (!source || g_type_is_a (g_list_model_get_item_type (source), MESH_TYPE_BASE_VERSION));
  gtk_filter_list_model_set_model (proxy->filtered, source);
}

GListModel *
mesh_version_proxy_model (MeshVersionProxy *proxy)
{
  return G_LIST_MODEL (proxy->sorted);
}

void
mesh_version_proxy_set_filter (MeshVersionProxy *proxy, MeshVersionField field, MeshFilter *filter)
{
  g_return_if_fail (field >= 0 && field < MESH_VERSION_FIELD_COUNT);
  if (proxy->filters[field] == filter)
    return;
  mesh_filter_free (proxy->filters[field]);
  proxy->filters[field] = filter;
  gtk_filter_changed (GTK_FILTER (proxy->filter), GTK_FILTER_CHANGE_DIFFERENT);
}

void
mesh_version_proxy_clear_filters (MeshVersionProxy *proxy)
{
  for (guint i = 0; i < MESH_VERSION_FIELD_COUNT; ++i)
    g_clear_pointer (&proxy->filters[i], mesh_filter_free);
  gtk_filter_changed (GTK_FILTER (proxy->filter), GTK_FILTER_CHANGE_DIFFERENT);
}

gint
mesh_version_proxy_find (MeshVersionProxy *proxy, const gchar *version)
{
  GListModel *model = mesh_version_proxy_model (proxy);
  const guint length = g_list_model_get_n_items (model);
  for (guint i = 0; i < length; ++i)
    {
      g_autoptr (MeshBaseVersion) item = g_list_model_get_item (model, i);
      g_autofree gchar *name = format_field (proxy, item, MESH_VERSION_NAME);
      if (g_strcmp0 (name, version) == 0)
        return i;
    }
  return -1;
}

static gboolean
true_field (MeshVersionProxy *proxy, MeshBaseVersion *version, MeshVersionField field)
{
  g_autoptr (GVariant) value = version_field (proxy, version, field);
  return value && g_variant_is_of_type (value, G_VARIANT_TYPE_BOOLEAN) && g_variant_get_boolean (value);
}

gint
mesh_version_proxy_recommended (MeshVersionProxy *proxy)
{
  GListModel *model = mesh_version_proxy_model (proxy);
  const guint length = g_list_model_get_n_items (model);
  if (!length)
    return -1;
  if (!has_field (proxy, MESH_VERSION_RECOMMENDED))
    return 0;
  for (guint i = length; i > 0; --i)
    {
      g_autoptr (MeshBaseVersion) item = g_list_model_get_item (model, i - 1);
      if (true_field (proxy, item, MESH_VERSION_RECOMMENDED))
        return i - 1;
    }
  return 0;
}

void
mesh_version_proxy_set_current (MeshVersionProxy *proxy, const gchar *version)
{
  if (g_strcmp0 (version, proxy->current) == 0)
    return;
  g_set_str (&proxy->current, version);
  g_signal_emit (proxy, presentation_changed, 0);
}

const MeshVersionField *
mesh_version_proxy_columns (MeshVersionProxy *proxy, guint *length)
{
  *length = proxy->columns_count;
  return proxy->columns;
}

const gchar *
mesh_version_proxy_title (MeshVersionField column)
{
  switch (column)
    {
    case MESH_VERSION_NAME:
      return _ ("Version");
    case MESH_VERSION_PARENT:
      return _ ("Minecraft");
    case MESH_VERSION_BRANCH:
      return _ ("Branch");
    case MESH_VERSION_TYPE:
      return _ ("Type");
    case MESH_VERSION_ARCHITECTURE:
      return _ ("Architecture");
    case MESH_VERSION_PATH:
      return _ ("Path");
    case MESH_VERSION_TIME:
      return _ ("Released");
    default:
      return "";
    }
}

const gchar *
mesh_version_proxy_column_tooltip (MeshVersionField column)
{
  switch (column)
    {
    case MESH_VERSION_NAME:
      return _ ("The name of the version.");
    case MESH_VERSION_PARENT:
      return _ ("Minecraft version");
    case MESH_VERSION_BRANCH:
      return _ ("The version's branch");
    case MESH_VERSION_TYPE:
      return _ ("The version's type");
    case MESH_VERSION_ARCHITECTURE:
      return _ ("CPU Architecture");
    case MESH_VERSION_PATH:
      return _ ("Filesystem path to this version");
    case MESH_VERSION_TIME:
      return _ ("Release date of this version");
    default:
      return "";
    }
}

gchar *
mesh_version_proxy_text (MeshVersionProxy *proxy, MeshBaseVersion *version, MeshVersionField column)
{
  g_autofree gchar *text = format_field (proxy, version, column);
  if (column == MESH_VERSION_NAME && g_strcmp0 (text, proxy->current) == 0)
    return mesh_format (C_ ("VersionProxyModel|", "%1 (installed)"), (const gchar *const[]){ text, NULL });
  return g_steal_pointer (&text);
}

const gchar *
mesh_version_proxy_indicator (MeshVersionProxy *proxy, MeshBaseVersion *version, guint position)
{
  if (!has_field (proxy, MESH_VERSION_RECOMMENDED))
    return NULL;
  if (true_field (proxy, version, MESH_VERSION_RECOMMENDED))
    return "star";
  const gboolean latest = has_field (proxy, MESH_VERSION_LATEST) ? true_field (proxy, version, MESH_VERSION_LATEST) : position == 0;
  return latest ? "bug" : NULL;
}

gchar *
mesh_version_proxy_tooltip (MeshVersionProxy *proxy, MeshBaseVersion *version, guint position)
{
  const gchar *icon = mesh_version_proxy_indicator (proxy, version, position);
  if (g_strcmp0 (icon, "star") == 0)
    return g_strdup (_ ("Recommended"));
  if (g_strcmp0 (icon, "bug") == 0)
    return g_strdup (_ ("Latest"));
  return format_field (proxy, version, MESH_VERSION_ID);
}
