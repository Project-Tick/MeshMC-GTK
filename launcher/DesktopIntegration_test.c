#include "DesktopIntegration.h"
#include "FileSystem.h"

#include <glib/gstdio.h>

typedef struct
{
    gchar *root;
    gchar *data;
    gchar *system;
    gchar *temporary;
    gchar *entry;
    gchar *icon;
    const gchar *system_dirs[2];
    MeshMenuLocations locations;
} Fixture;

static void setup(Fixture *fixture, gconstpointer unused)
{
    (void)unused;
    g_autoptr(GError) error = NULL;
    fixture->root = g_dir_make_tmp("meshmc-menu-XXXXXX", &error);
    g_assert_no_error(error);
    fixture->data = g_build_filename(fixture->root, "data", NULL);
    fixture->system = g_build_filename(fixture->root, "system", NULL);
    fixture->temporary = g_build_filename(fixture->root, "tmp", NULL);
    fixture->entry = g_build_filename(fixture->data, "applications", "org.projecttick.MeshMC.desktop", NULL);
    fixture->icon = g_build_filename(fixture->data, "icons", "hicolor", "scalable", "apps", "org.projecttick.MeshMC.svg", NULL);
    fixture->system_dirs[0] = fixture->system;
    fixture->system_dirs[1] = NULL;
    const gchar logo[] = "<svg xmlns=\"http://www.w3.org/2000/svg\"/>";
    fixture->locations = (MeshMenuLocations){
        .data_home = fixture->data, .system_data_dirs = fixture->system_dirs,
        .temporary_directory = fixture->temporary, .icon = g_bytes_new(logo, sizeof(logo) - 1),
    };
}

static void teardown(Fixture *fixture, gconstpointer unused)
{
    (void)unused;
    g_autoptr(GError) error = NULL;
    g_assert_true(mesh_fs_remove(fixture->root, &error));
    g_assert_no_error(error);
    g_bytes_unref(fixture->locations.icon);
    g_free(fixture->root);
    g_free(fixture->data);
    g_free(fixture->system);
    g_free(fixture->temporary);
    g_free(fixture->entry);
    g_free(fixture->icon);
}

static gchar *make_copy(Fixture *fixture, const gchar *name)
{
    g_autofree gchar *folder = g_build_filename(fixture->root, name, NULL);
    g_autofree gchar *script = g_build_filename(folder, "MeshMC", NULL);
    g_autoptr(GError) error = NULL;
    g_assert_true(mesh_fs_ensure_directory(folder, &error));
    g_assert_true(g_file_set_contents(script, "#!/bin/sh\n", -1, &error));
    g_assert_cmpint(g_chmod(script, 0700), ==, 0);
    g_assert_no_error(error);
    return g_steal_pointer(&folder);
}

static GKeyFile *read_entry(Fixture *fixture)
{
    GKeyFile *file = g_key_file_new();
    g_autoptr(GError) error = NULL;
    g_assert_true(g_key_file_load_from_file(file, fixture->entry, G_KEY_FILE_NONE, &error));
    g_assert_no_error(error);
    return file;
}

static void assert_owner(Fixture *fixture, const gchar *root)
{
    g_autoptr(GKeyFile) file = read_entry(fixture);
    g_autofree gchar *owner = g_key_file_get_string(file, "Desktop Entry", "X-MeshMC-Root", NULL);
    g_assert_cmpstr(owner, ==, root);
}

static void writes_entry(Fixture *fixture, gconstpointer unused)
{
    (void)unused;
    g_autofree gchar *root = make_copy(fixture, "copy");
    g_auto(MeshMenuStatus) status = mesh_desktop_menu_status(root, &fixture->locations);
    g_assert_cmpint(status.state, ==, MESH_MENU_OURS);
    g_autoptr(GError) error = NULL;
    g_assert_true(mesh_desktop_menu_update(root, TRUE, &fixture->locations, &error));
    g_assert_no_error(error);
    g_autoptr(GKeyFile) file = read_entry(fixture);
    g_autofree gchar *icon = g_key_file_get_string(file, "Desktop Entry", "Icon", NULL);
    g_autofree gchar *class_name = g_key_file_get_string(file, "Desktop Entry", "StartupWMClass", NULL);
    g_autofree gchar *exec = g_key_file_get_string(file, "Desktop Entry", "Exec", NULL);
    g_autofree gchar *expected = g_strdup_printf("\"%s/MeshMC\"", root);
    g_assert_cmpstr(icon, ==, mesh_desktop_application_id());
    g_assert_cmpstr(class_name, ==, "MeshMC");
    g_assert_cmpstr(exec, ==, expected);
    g_assert_false(g_key_file_get_boolean(file, "Desktop Entry", "NoDisplay", NULL));
    assert_owner(fixture, root);
    g_autoptr(GBytes) wrote_icon = mesh_fs_read(fixture->icon, &error);
    g_assert_no_error(error);
    g_assert_true(g_bytes_equal(wrote_icon, fixture->locations.icon));
    g_assert_true(mesh_desktop_menu_update(root, FALSE, &fixture->locations, &error));
    g_clear_pointer(&file, g_key_file_unref);
    file = read_entry(fixture);
    g_assert_true(g_key_file_get_boolean(file, "Desktop Entry", "NoDisplay", NULL));
}

static void ownership(Fixture *fixture, gconstpointer unused)
{
    (void)unused;
    g_autofree gchar *first = make_copy(fixture, "first");
    g_autofree gchar *second = make_copy(fixture, "second");
    g_autoptr(GError) error = NULL;
    g_assert_true(mesh_desktop_menu_update(first, TRUE, &fixture->locations, &error));
    g_assert_true(mesh_desktop_menu_update(second, TRUE, &fixture->locations, &error));
    g_assert_no_error(error);
    assert_owner(fixture, first);
    g_auto(MeshMenuStatus) status = mesh_desktop_menu_status(second, &fixture->locations);
    g_assert_cmpint(status.state, ==, MESH_MENU_OTHER);
    g_assert_cmpstr(status.other, ==, first);
    g_assert_true(mesh_desktop_menu_take_over(second, FALSE, &fixture->locations, &error));
    assert_owner(fixture, second);
    g_autofree gchar *script = g_build_filename(second, "MeshMC", NULL);
    g_assert_true(mesh_fs_remove(script, &error));
    g_assert_true(mesh_desktop_menu_update(first, TRUE, &fixture->locations, &error));
    g_assert_no_error(error);
    assert_owner(fixture, first);
}

static void packaging(Fixture *fixture, gconstpointer unused)
{
    (void)unused;
    g_autofree gchar *root = make_copy(fixture, "copy");
    g_autoptr(GError) error = NULL;
    const gchar user_entry[] = "[Desktop Entry]\nType=Application\nName=Mine\nExec=/usr/bin/other\n";
    g_autoptr(GBytes) bytes = g_bytes_new_static(user_entry, sizeof(user_entry) - 1);
    g_assert_true(mesh_fs_write(fixture->entry, bytes, &error));
    g_assert_true(mesh_desktop_menu_update(root, TRUE, &fixture->locations, &error));
    g_autoptr(GBytes) retained = mesh_fs_read(fixture->entry, &error);
    g_assert_no_error(error);
    g_assert_true(g_bytes_equal(retained, bytes));

    g_assert_true(mesh_desktop_menu_take_over(root, TRUE, &fixture->locations, &error));
    g_autofree gchar *installed = g_build_filename(fixture->system, "applications", "org.projecttick.MeshMC.desktop", NULL);
    g_assert_true(mesh_fs_write(installed, bytes, &error));
    g_assert_no_error(error);
    g_auto(MeshMenuStatus) status = mesh_desktop_menu_status(root, &fixture->locations);
    g_assert_cmpint(status.state, ==, MESH_MENU_PACKAGED);
    g_assert_true(mesh_desktop_menu_update(root, TRUE, &fixture->locations, &error));
    g_assert_no_error(error);
    g_assert_false(g_file_test(fixture->entry, G_FILE_TEST_EXISTS));
    g_assert_false(g_file_test(fixture->icon, G_FILE_TEST_EXISTS));
    g_assert_false(mesh_desktop_menu_take_over(root, TRUE, &fixture->locations, &error));
    g_assert_error(error, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED);
}

static void quoting(Fixture *fixture, gconstpointer unused)
{
    (void)unused;
    g_autofree gchar *temporary = make_copy(fixture, "tmp/extracted");
    g_auto(MeshMenuStatus) status = mesh_desktop_menu_status(temporary, &fixture->locations);
    g_assert_cmpint(status.state, ==, MESH_MENU_UNAVAILABLE);
    g_assert_nonnull(status.why);
    g_autoptr(GError) error = NULL;
    g_assert_true(mesh_desktop_menu_update(temporary, TRUE, &fixture->locations, &error));
    g_assert_false(g_file_test(fixture->entry, G_FILE_TEST_EXISTS));

    g_autofree gchar *root = make_copy(fixture, "with space $HOME \"quoted\" %f");
    g_assert_true(mesh_desktop_menu_update(root, TRUE, &fixture->locations, &error));
    g_assert_no_error(error);
    g_autoptr(GKeyFile) file = read_entry(fixture);
    g_autofree gchar *exec = g_key_file_get_string(file, "Desktop Entry", "Exec", NULL);
    g_assert_true(g_str_has_suffix(exec, "with space \\$HOME \\\"quoted\\\" %%f/MeshMC\""));
    assert_owner(fixture, root);
}

int main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);
    g_test_add("/desktop/writes-entry", Fixture, NULL, setup, writes_entry, teardown);
    g_test_add("/desktop/ownership", Fixture, NULL, setup, ownership, teardown);
    g_test_add("/desktop/packaging", Fixture, NULL, setup, packaging, teardown);
    g_test_add("/desktop/quoting-and-temporary", Fixture, NULL, setup, quoting, teardown);
    return g_test_run();
}
