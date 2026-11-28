#include "modplatform/PackContents.h"
#include "Json.h"

gchar *mesh_pack_contents_path(const gchar *root)
{
    return g_build_filename(root, "pack-contents.json", NULL);
}

gchar *mesh_pack_contents_normalize(const gchar *path)
{
    if (!path || !*path)
        return NULL;
    g_autofree gchar *slashed = g_strdup(path);
    for (gchar *p = slashed; *p; ++p)
        if (*p == '\\')
            *p = '/';
    if (g_path_is_absolute(slashed) || slashed[0] == '/' || strchr(slashed, ':'))
        return NULL;
    g_autofree gchar *clean = mesh_fs_combine(".", slashed);
    if (g_str_equal(clean, ".") || g_str_equal(clean, "..") || g_str_has_prefix(clean, "../"))
        return NULL;
    return g_steal_pointer(&clean);
}

static gint compare_paths(gconstpointer left, gconstpointer right)
{
    return g_strcmp0(*(const gchar *const *)left, *(const gchar *const *)right);
}

static GPtrArray *normalize_all(GPtrArray *paths)
{
    GPtrArray *cleaned = g_ptr_array_new_with_free_func(g_free);
    g_autoptr(GHashTable) seen = g_hash_table_new(g_str_hash, g_str_equal);
    for (guint i = 0; paths && i < paths->len; ++i)
    {
        g_autofree gchar *path = mesh_pack_contents_normalize(paths->pdata[i]);
        if (path && !g_hash_table_contains(seen, path))
        {
            g_hash_table_add(seen, path);
            g_ptr_array_add(cleaned, g_steal_pointer(&path));
        }
    }
    g_ptr_array_sort(cleaned, compare_paths);
    return cleaned;
}

GPtrArray *mesh_pack_contents_read(const gchar *root, GError **error)
{
    g_autofree gchar *path = mesh_pack_contents_path(root);
    g_autoptr(JsonNode) node = mesh_json_read(path, TRUE, error);
    JsonObject *object = node ? mesh_json_require_object(node, "Pack contents", error) : NULL;
    if (!object)
        return NULL;
    gint64 format;
    JsonNode *format_node = json_object_get_member(object, "formatVersion");
    if (!mesh_json_require_integer(format_node, "Pack contents formatVersion", 1, 1, &format, error))
        return NULL;
    JsonArray *array = mesh_json_require_array(json_object_get_member(object, "paths"), "Pack contents paths", error);
    if (!array)
        return NULL;
    g_autoptr(GPtrArray) paths = g_ptr_array_new();
    for (guint i = 0; i < json_array_get_length(array); ++i)
    {
        const gchar *text = mesh_json_require_string(json_array_get_element(array, i), NULL, NULL);
        if (text)
            g_ptr_array_add(paths, (gpointer)text);
    }
    return normalize_all(paths);
}

gboolean mesh_pack_contents_write(const gchar *root, GPtrArray *paths, GError **error)
{
    g_autoptr(GPtrArray) normalized = normalize_all(paths);
    JsonArray *array = json_array_new();
    for (guint i = 0; i < normalized->len; ++i)
        json_array_add_string_element(array, normalized->pdata[i]);
    JsonObject *object = json_object_new();
    json_object_set_int_member(object, "formatVersion", 1);
    json_object_set_array_member(object, "paths", array);
    g_autoptr(JsonNode) node = json_node_new(JSON_NODE_OBJECT);
    json_node_take_object(node, object);
    g_autofree gchar *path = mesh_pack_contents_path(root);
    return mesh_json_write(node, path, error);
}

gchar *mesh_pack_contents_canonical(const gchar *path)
{
    static const gchar suffix[] = ".disabled";
    if (g_str_has_suffix(path, suffix))
        return g_strndup(path, strlen(path) - strlen(suffix));
    return g_strdup(path);
}

static gchar *counterpart(const gchar *path)
{
    static const gchar suffix[] = ".disabled";
    const gsize length = strlen(path);
    if (length < sizeof(suffix) - 1 ||
        g_ascii_strcasecmp(path + length - (sizeof(suffix) - 1), suffix) != 0)
        return g_strconcat(path, suffix, NULL);
    const gsize stem = length - (sizeof(suffix) - 1);
    return stem && path[stem - 1] != '/' ? g_strndup(path, stem) : NULL;
}

GPtrArray *mesh_pack_contents_stale(GPtrArray *previous, GPtrArray *incoming)
{
    g_autoptr(GPtrArray) old = normalize_all(previous);
    g_autoptr(GPtrArray) current = normalize_all(incoming);
    g_autoptr(GHashTable) shipped = g_hash_table_new(g_str_hash, g_str_equal);
    for (guint i = 0; i < current->len; ++i)
        g_hash_table_add(shipped, current->pdata[i]);

    g_autoptr(GPtrArray) stale = g_ptr_array_new_with_free_func(g_free);
    for (guint i = 0; i < old->len; ++i)
    {
        const gchar *path = old->pdata[i];
        if (g_hash_table_contains(shipped, path))
            continue;
        g_ptr_array_add(stale, g_strdup(path));
        g_autofree gchar *other = counterpart(path);
        if (other && !g_hash_table_contains(shipped, other))
            g_ptr_array_add(stale, g_steal_pointer(&other));
    }
    return normalize_all(stale);
}
