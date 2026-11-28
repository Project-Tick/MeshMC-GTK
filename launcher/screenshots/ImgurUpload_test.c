#include "screenshots/ImgurAlbumCreation.h"
#include <string.h>

static void album_form(void)
{
    g_autoptr(GError) error = NULL;
    g_autoptr(GPtrArray) shots = g_ptr_array_new_with_free_func(g_object_unref);
    g_autoptr(GFile) file = g_file_new_for_path("screenshot.png");
    g_ptr_array_add(shots, mesh_screenshot_new(file));
    g_assert_null(mesh_imgur_album_form(shots, &error));
    g_assert_error(error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT);
    g_clear_error(&error);
    mesh_screenshot_set_upload(shots->pdata[0], "one", "first", "https://i.imgur.com/1.png");
    g_ptr_array_add(shots, mesh_screenshot_new(file));
    mesh_screenshot_set_upload(shots->pdata[1], "two", "a&b", "https://i.imgur.com/2.png");
    g_autoptr(GBytes) body = mesh_imgur_album_form(shots, &error);
    g_assert_no_error(error);
    const gchar *expected = "deletehashes=first,a%26b&title=Minecraft%20Screenshots&privacy=hidden";
    gsize size;
    const gchar *data = g_bytes_get_data(body, &size);
    g_assert_cmpmem(data, size, expected, strlen(expected));
}
int main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);
    g_test_add_func("/imgur/album-form", album_form);
    return g_test_run();
}
