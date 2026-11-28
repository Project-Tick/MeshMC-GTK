#include "settings/INISettingsObject.h"
#include "settings/INIFile.h"

static GHashTable *read_or_new(const gchar *path, GError **error)
{
    g_autoptr(GError) failure = NULL;
    GHashTable *values = mesh_ini_read(path, &failure);
    if (values)
        return values;
    if (g_error_matches(failure, G_FILE_ERROR, G_FILE_ERROR_NOENT))
        return mesh_ini_new();
    g_propagate_error(error, g_steal_pointer(&failure));
    return NULL;
}

MeshSettings *mesh_ini_settings_new(const gchar *path, GError **error)
{
    g_autoptr(GHashTable) values = read_or_new(path, error);
    if (!values)
        return NULL;
    MeshSettings *store = mesh_settings_new();
    mesh_settings_attach_ini(store, path, values);
    return store;
}

gboolean mesh_ini_settings_set_path(MeshSettings *store, const gchar *path, GError **error)
{
    if (!mesh_settings_save(store, error))
        return FALSE;
    g_autoptr(GHashTable) values = read_or_new(path, error);
    if (!values)
        return FALSE;
    mesh_settings_attach_ini(store, path, values);
    return TRUE;
}

static GVariant *instance_get(gpointer data, const gchar *key)
{
    return mesh_settings_get(data, key);
}

static GVariant *instance_default(gpointer data, const gchar *key)
{
    return mesh_settings_default(data, key);
}

static gboolean instance_set(gpointer data, const gchar *key, GVariant *value, GError **error)
{
    return mesh_settings_set(data, key, value, error);
}

static gboolean instance_reload(gpointer data, GError **error)
{
    return mesh_settings_reload(data, error);
}

MeshInstanceSettings mesh_settings_instance_backend(MeshSettings *store)
{
    return (MeshInstanceSettings){
        .data = g_object_ref(store),
        .destroy = g_object_unref,
        .get = instance_get,
        .get_default = instance_default,
        .set = instance_set,
        .reload = instance_reload,
    };
}
