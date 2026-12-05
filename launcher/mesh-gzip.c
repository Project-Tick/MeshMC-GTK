#include "mesh-gzip.h"

static GBytes *
convert_bytes (GBytes *input, GConverter *converter, GError **error)
{
  g_autoptr (GInputStream) source = g_memory_input_stream_new_from_bytes (input);
  g_autoptr (GInputStream) converted = g_converter_input_stream_new (source, converter);
  g_autoptr (GOutputStream) output = g_memory_output_stream_new_resizable ();

  if (g_output_stream_splice (output, converted, G_OUTPUT_STREAM_SPLICE_CLOSE_TARGET, NULL, error) < 0)
    return NULL;

  return g_memory_output_stream_steal_as_bytes (G_MEMORY_OUTPUT_STREAM (output));
}

GBytes *
mesh_gzip_compress (GBytes *input, GError **error)
{
  if (g_bytes_get_size (input) == 0)
    return g_bytes_ref (input);
  g_autoptr (GZlibCompressor) compressor = g_zlib_compressor_new (G_ZLIB_COMPRESSOR_FORMAT_GZIP, -1);
  return convert_bytes (input, G_CONVERTER (compressor), error);
}

GBytes *
mesh_gzip_decompress (GBytes *input, GError **error)
{
  if (g_bytes_get_size (input) == 0)
    return g_bytes_ref (input);
  g_autoptr (GZlibDecompressor) decompressor = g_zlib_decompressor_new (G_ZLIB_COMPRESSOR_FORMAT_GZIP);
  return convert_bytes (input, G_CONVERTER (decompressor), error);
}

GBytes *
mesh_gzip_decompress_limited (GBytes *input, gsize limit, GError **error)
{
  if (g_bytes_get_size (input) == 0)
    return g_bytes_ref (input);
  g_autoptr (GZlibDecompressor) decompressor = g_zlib_decompressor_new (G_ZLIB_COMPRESSOR_FORMAT_GZIP);
  g_autoptr (GInputStream) source = g_memory_input_stream_new_from_bytes (input);
  g_autoptr (GInputStream) stream = g_converter_input_stream_new (source, G_CONVERTER (decompressor));
  g_autoptr (GByteArray) bytes = g_byte_array_new ();
  guint8 buffer[16 * 1024];
  gssize length;
  while ((length = g_input_stream_read (stream, buffer, sizeof buffer, NULL, error)) > 0)
    {
      if ((gsize) length > MIN (limit, G_MAXUINT) - bytes->len)
        {
          g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_NO_SPACE, "GZIP data exceeds the size limit");
          return NULL;
        }
      g_byte_array_append (bytes, buffer, (guint) length);
    }
  return length < 0 ? NULL : g_byte_array_free_to_bytes (g_steal_pointer (&bytes));
}
