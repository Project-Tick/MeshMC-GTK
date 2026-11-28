#include "VersionFile.h"

struct _MeshVersionFile
{
    grefcount refs;
    JsonObject *document;
    GPtrArray *requires;
    GPtrArray *conflicts;
    GPtrArray *warnings;
};

MeshVersionFile *mesh_version_file_new(JsonObject *document, GPtrArray *requires, GPtrArray *conflicts,
                                       GPtrArray *warnings)
{
    MeshVersionFile *file = g_new(MeshVersionFile, 1);
    g_ref_count_init(&file->refs);
    file->document = json_object_ref(document);
    file->requires = g_ptr_array_ref(requires);
    file->conflicts = g_ptr_array_ref(conflicts);
    file->warnings = g_ptr_array_ref(warnings);
    return file;
}
MeshVersionFile *mesh_version_file_ref(MeshVersionFile *file)
{
    g_ref_count_inc(&file->refs);
    return file;
}
void mesh_version_file_unref(MeshVersionFile *file)
{
    if (g_ref_count_dec(&file->refs))
    {
        json_object_unref(file->document);
        g_ptr_array_unref(file->requires);
        g_ptr_array_unref(file->conflicts);
        g_ptr_array_unref(file->warnings);
        g_free(file);
    }
}
JsonObject *mesh_version_file_document(MeshVersionFile *file) { return file->document; }
GPtrArray *mesh_version_file_requires(MeshVersionFile *file) { return file->requires; }
GPtrArray *mesh_version_file_conflicts(MeshVersionFile *file) { return file->conflicts; }
GPtrArray *mesh_version_file_warnings(MeshVersionFile *file) { return file->warnings; }

const gchar *mesh_version_file_string(MeshVersionFile *file, const gchar *key)
{
    const gchar *value = mesh_json_require_string(json_object_get_member(file->document, key), key, NULL);
    return value ? value : "";
}
