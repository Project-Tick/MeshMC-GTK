#include "GZip.h"

static void test_round_trip(void)
{
    const gsize size = 10 * 1024 * 1024;
    g_autoptr(GRand) random = g_rand_new_with_seed(12);
    g_autofree guint8 *buffer = g_malloc(size);
    for (gsize i = 0; i < size; ++i)
        buffer[i] = g_rand_int_range(random, 0, 256);

    for (gsize previous = 1, length = 1; length < size;)
    {
        g_autoptr(GBytes) input = g_bytes_new_static(buffer, length);
        g_autoptr(GError) error = NULL;
        g_autoptr(GBytes) compressed = mesh_gzip_compress(input, &error);
        g_assert_no_error(error);
        g_assert_nonnull(compressed);
        g_autoptr(GBytes) output = mesh_gzip_decompress(compressed, &error);
        g_assert_no_error(error);
        g_assert_nonnull(output);
        g_assert_true(g_bytes_equal(input, output));

        const gsize next = previous + length;
        previous = length;
        length = next;
    }
}

static void test_empty(void)
{
    g_autoptr(GBytes) empty = g_bytes_new_static("", 0);
    g_autoptr(GError) error = NULL;
    g_autoptr(GBytes) compressed = mesh_gzip_compress(empty, &error);
    g_assert_no_error(error);
    g_assert_nonnull(compressed);
    g_assert_cmpuint(g_bytes_get_size(compressed), ==, 0);
    g_autoptr(GBytes) output = mesh_gzip_decompress(empty, &error);
    g_assert_no_error(error);
    g_assert_nonnull(output);
    g_assert_cmpuint(g_bytes_get_size(output), ==, 0);
}

static void test_truncated_stream(void)
{
    g_autoptr(GError) error = NULL;
    g_autoptr(GBytes) input = g_bytes_new_static("MeshMC", 6);
    g_autoptr(GBytes) compressed = mesh_gzip_compress(input, &error);
    g_assert_no_error(error);
    g_assert_nonnull(compressed);
    g_autoptr(GBytes) truncated = g_bytes_new_from_bytes(compressed, 0, g_bytes_get_size(compressed) - 1);
    g_autoptr(GBytes) output = mesh_gzip_decompress(truncated, &error);
    g_assert_error(error, G_IO_ERROR, G_IO_ERROR_PARTIAL_INPUT);
    g_assert_null(output);
}

int main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);
    g_test_add_func("/gzip/round-trip", test_round_trip);
    g_test_add_func("/gzip/empty", test_empty);
    g_test_add_func("/gzip/truncated-stream", test_truncated_stream);
    return g_test_run();
}
