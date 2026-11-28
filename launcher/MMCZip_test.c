#include "MMCZip.h"
#include "archive/ExportToZipTask.h"

#include <archive.h>
#include <archive_entry.h>
#include <glib/gstdio.h>

typedef struct
{
    gchar *directory;
    gchar *zip;
    gchar *target;
} Fixture;

static void setup(Fixture *fixture, gconstpointer unused)
{
    (void)unused;
    g_autoptr(GError) error = NULL;
    fixture->directory = g_dir_make_tmp("meshmc-zip-test-XXXXXX", &error);
    g_assert_no_error(error);
    fixture->zip = g_build_filename(fixture->directory, "export.zip", NULL);
    fixture->target = g_build_filename(fixture->directory, "target", NULL);
}

static void teardown(Fixture *fixture, gconstpointer unused)
{
    (void)unused;
    g_autoptr(GError) error = NULL;
    g_assert_true(mesh_fs_remove(fixture->directory, &error));
    g_assert_no_error(error);
    g_free(fixture->directory);
    g_free(fixture->zip);
    g_free(fixture->target);
}

static gboolean exclude_file(const gchar *name, gpointer data)
{
    return g_str_equal(name, data);
}

static void compress_directory(Fixture *fixture, gconstpointer unused)
{
    (void)unused;
    g_autoptr(GError) error = NULL;
    g_autofree gchar *empty = g_build_filename(fixture->directory, "empty", NULL);
    g_autofree gchar *hidden = g_build_filename(fixture->directory, ".hidden", NULL);
    g_autofree gchar *skip = g_build_filename(fixture->directory, "skip.txt", NULL);
    g_autoptr(GBytes) bytes = g_bytes_new_static("data", 4);
    g_assert_true(mesh_fs_ensure_directory(empty, &error));
    g_assert_true(mesh_fs_write(hidden, bytes, &error));
    g_assert_true(mesh_fs_write(skip, bytes, &error));
    g_assert_true(mesh_zip_compress_directory(fixture->zip, fixture->directory, "instance",
                                              exclude_file, "skip.txt", &error));
    g_assert_no_error(error);

    g_autoptr(GPtrArray) extracted = mesh_zip_extract(fixture->zip, "instance/", fixture->target, -1,
                                                    NULL, NULL, NULL, &error);
    g_assert_no_error(error);
    g_assert_nonnull(extracted);
    g_assert_cmpuint(extracted->len, ==, 2);
    g_assert_true(g_str_has_suffix(g_ptr_array_index(extracted, 0), "/empty/"));
    g_assert_true(g_str_has_suffix(g_ptr_array_index(extracted, 1), "/.hidden"));
    g_autoptr(GBytes) result = mesh_fs_read(g_ptr_array_index(extracted, 1), &error);
    g_assert_no_error(error);
    g_assert_true(g_bytes_equal(bytes, result));
}

static void limit(Fixture *fixture, gconstpointer unused)
{
    (void)unused;
    g_autoptr(GError) error = NULL;
    const gchar payload[] = "payload";
    g_autoptr(GBytes) bytes = g_bytes_new_static(payload, sizeof(payload) - 1);
    const MeshZipEntry entries[] = {
        {.name = "theme/", .directory = TRUE},
        {.name = "theme/theme.json", .contents = bytes},
        {.name = "theme/resources/a.svg", .contents = bytes},
        {.name = "other.txt", .contents = bytes},
    };
    g_assert_true(mesh_zip_write(fixture->zip, entries, G_N_ELEMENTS(entries), NULL, NULL, NULL, &error));
    g_assert_no_error(error);

    g_autoptr(GPtrArray) rejected = mesh_zip_extract(fixture->zip, "theme/", fixture->target, 7,
                                                    NULL, NULL, NULL, &error);
    g_assert_null(rejected);
    g_assert_error(error, G_IO_ERROR, G_IO_ERROR_NO_SPACE);
    g_assert_false(g_file_test(fixture->target, G_FILE_TEST_EXISTS));
    g_clear_error(&error);

    g_autoptr(GPtrArray) extracted = mesh_zip_extract(fixture->zip, "theme/", fixture->target, 14,
                                                     NULL, NULL, NULL, &error);
    g_assert_no_error(error);
    g_assert_cmpuint(extracted->len, ==, 2);
    g_autoptr(GPtrArray) folders = mesh_zip_find_files(fixture->zip, "theme.json", NULL, &error);
    g_assert_no_error(error);
    g_assert_cmpuint(folders->len, ==, 1);
    g_assert_cmpstr(g_ptr_array_index(folders, 0), ==, "theme/");
}

static void make_unsafe_zip(const gchar *path, const gchar *escape)
{
    struct archive *zip = archive_write_new();
    g_assert_cmpint(archive_write_set_format_zip(zip), ==, ARCHIVE_OK);
    g_assert_cmpint(archive_write_open_filename(zip, path), ==, ARCHIVE_OK);
    const gchar *names[] = {"fine.txt", escape};
    for (guint i = 0; i < G_N_ELEMENTS(names); ++i)
    {
        struct archive_entry *entry = archive_entry_new();
        archive_entry_set_pathname(entry, names[i]);
        archive_entry_set_filetype(entry, AE_IFREG);
        archive_entry_set_perm(entry, 0644);
        archive_entry_set_size(entry, 4);
        g_assert_cmpint(archive_write_header(zip, entry), ==, ARCHIVE_OK);
        g_assert_cmpint(archive_write_data(zip, "data", 4), ==, 4);
        archive_entry_free(entry);
    }
    g_assert_cmpint(archive_write_free(zip), ==, ARCHIVE_OK);
}

static void traversal(Fixture *fixture, gconstpointer name)
{
    make_unsafe_zip(fixture->zip, name);
    g_autoptr(GError) error = NULL;
    g_autoptr(GPtrArray) extracted = mesh_zip_extract(fixture->zip, NULL, fixture->target, -1,
                                                     NULL, NULL, NULL, &error);
    g_assert_error(error, G_IO_ERROR, G_IO_ERROR_INVALID_FILENAME);
    g_assert_null(extracted);
    g_assert_false(g_file_test(fixture->target, G_FILE_TEST_EXISTS));
}

typedef struct
{
    GMainLoop *loop;
    GError *error;
    guint last_done;
    guint total;
} AsyncResult;

static void export_finished(GObject *source, GAsyncResult *result, gpointer data)
{
    AsyncResult *state = data;
    g_assert_true(g_main_context_is_owner(g_main_loop_get_context(state->loop)));
    mesh_export_zip_finish(G_FILE(source), result, &state->error);
    g_main_loop_quit(state->loop);
}

static void export_progress(const gchar *name, guint done, guint total, gpointer data)
{
    AsyncResult *state = data;
    (void)name;
    g_assert_true(g_main_context_is_owner(g_main_loop_get_context(state->loop)));
    g_assert_cmpuint(done, >=, state->last_done);
    state->last_done = done;
    state->total = total;
}

static void async_export(Fixture *fixture, gconstpointer unused)
{
    (void)unused;
    g_autoptr(GError) error = NULL;
    g_autoptr(GMainLoop) loop = g_main_loop_new(NULL, FALSE);
    g_autoptr(GBytes) payload = g_bytes_new_static("data", 4);
    g_autofree gchar *source = g_build_filename(fixture->directory, "data", NULL);
    g_assert_true(mesh_fs_write(source, payload, &error));
    g_assert_no_error(error);

    g_autoptr(GFile) destination = g_file_new_for_path(fixture->zip);
    g_autoptr(GHashTable) extras = g_hash_table_new(g_str_hash, g_str_equal);
    g_hash_table_insert(extras, "manifest.json", payload);
    const gchar *files[] = {"data", "missing", NULL};
    const gchar *exclude[] = {"missing", NULL};
    AsyncResult state = {.loop = loop};
    mesh_export_zip_async(destination, fixture->directory, files, "overrides/", exclude, extras,
                          NULL, export_progress, &state, export_finished, &state);
    g_main_loop_run(loop);
    g_assert_no_error(state.error);
    g_assert_cmpuint(state.last_done, ==, 3);
    g_assert_cmpuint(state.total, ==, 3);

    g_autoptr(GPtrArray) extracted = mesh_zip_extract(fixture->zip, NULL, fixture->target, -1,
                                                    NULL, NULL, NULL, &error);
    g_assert_no_error(error);
    g_assert_cmpuint(extracted->len, ==, 2);
    g_assert_true(g_str_has_suffix(g_ptr_array_index(extracted, 0), "/manifest.json"));
    g_assert_true(g_str_has_suffix(g_ptr_array_index(extracted, 1), "/overrides/data"));

    g_autoptr(GCancellable) cancellable = g_cancellable_new();
    g_autoptr(GBytes) previous = mesh_fs_read(fixture->zip, &error);
    g_assert_no_error(error);
    g_cancellable_cancel(cancellable);
    mesh_export_zip_async(destination, fixture->directory, files, "overrides/", exclude, extras,
                          cancellable, NULL, NULL, export_finished, &state);
    g_main_loop_run(loop);
    g_assert_error(state.error, G_IO_ERROR, G_IO_ERROR_CANCELLED);
    g_clear_error(&state.error);
    g_autoptr(GBytes) unchanged = mesh_fs_read(fixture->zip, &error);
    g_assert_no_error(error);
    g_assert_true(g_bytes_equal(previous, unchanged));
}

static void jar_priority(Fixture *fixture, gconstpointer unused)
{
    (void)unused;
    g_autoptr(GError) error = NULL;
    g_autofree gchar *base = g_build_filename(fixture->directory, "base.jar", NULL);
    g_autofree gchar *mod = g_build_filename(fixture->directory, "mod.zip", NULL);
    g_autoptr(GBytes) base_content = g_bytes_new_static("base", 4);
    g_autoptr(GBytes) mod_content = g_bytes_new_static("mod", 3);
    const MeshZipEntry base_entries[] = {
        {.name = "META-INF/MANIFEST.MF", .contents = base_content},
        {.name = "overlaid.class", .contents = base_content},
        {.name = "original.class", .contents = base_content},
    };
    const MeshZipEntry mod_entries[] = {{.name = "overlaid.class", .contents = mod_content}};
    g_assert_true(mesh_zip_write(base, base_entries, G_N_ELEMENTS(base_entries), NULL, NULL, NULL, &error));
    g_assert_true(mesh_zip_write(mod, mod_entries, G_N_ELEMENTS(mod_entries), NULL, NULL, NULL, &error));
    const MeshJarMod mods[] = {{.path = mod, .kind = MESH_JAR_MOD_ZIP, .enabled = TRUE}};
    g_assert_true(mesh_zip_create_modded_jar(base, fixture->zip, mods, G_N_ELEMENTS(mods), &error));
    g_assert_no_error(error);

    g_autoptr(GPtrArray) extracted = mesh_zip_extract(fixture->zip, NULL, fixture->target, -1, NULL, NULL, NULL, &error);
    g_assert_no_error(error);
    g_assert_cmpuint(extracted->len, ==, 2);
    g_autoptr(GBytes) contents = mesh_fs_read(g_ptr_array_index(extracted, 0), &error);
    g_assert_no_error(error);
    g_assert_true(g_bytes_equal(mod_content, contents));
}

int main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);
    g_test_add("/zip/compress-directory", Fixture, NULL, setup, compress_directory, teardown);
    g_test_add("/zip/extraction-limit", Fixture, NULL, setup, limit, teardown);
    g_test_add("/zip/refuses-parent-entry", Fixture, "../escaped.txt", setup, traversal, teardown);
    g_test_add("/zip/refuses-nested-parent-entry", Fixture, "folder/../../escaped.txt", setup, traversal, teardown);
    g_test_add("/zip/export-async", Fixture, NULL, setup, async_export, teardown);
    g_test_add("/zip/jar-priority", Fixture, NULL, setup, jar_priority, teardown);
    return g_test_run();
}
