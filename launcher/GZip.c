#include "GZip.h"

static GBytes *convert_bytes(GBytes *input, GConverter *converter, GError **error)
{
    g_autoptr(GInputStream) source = g_memory_input_stream_new_from_bytes(input);
    g_autoptr(GInputStream) converted = g_converter_input_stream_new(source, converter);
    g_autoptr(GOutputStream) output = g_memory_output_stream_new_resizable();

    if (g_output_stream_splice(output, converted, G_OUTPUT_STREAM_SPLICE_CLOSE_TARGET, NULL, error) < 0)
        return NULL;

    return g_memory_output_stream_steal_as_bytes(G_MEMORY_OUTPUT_STREAM(output));
}

GBytes *mesh_gzip_compress(GBytes *input, GError **error)
{
    if (g_bytes_get_size(input) == 0)
        return g_bytes_ref(input);
    g_autoptr(GZlibCompressor) compressor = g_zlib_compressor_new(G_ZLIB_COMPRESSOR_FORMAT_GZIP, -1);
    return convert_bytes(input, G_CONVERTER(compressor), error);
}

GBytes *mesh_gzip_decompress(GBytes *input, GError **error)
{
    if (g_bytes_get_size(input) == 0)
        return g_bytes_ref(input);
    g_autoptr(GZlibDecompressor) decompressor = g_zlib_decompressor_new(G_ZLIB_COMPRESSOR_FORMAT_GZIP);
    return convert_bytes(input, G_CONVERTER(decompressor), error);
}
