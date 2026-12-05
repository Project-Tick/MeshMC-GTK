#pragma once

#include <gio/gio.h>

G_BEGIN_DECLS

typedef struct
{
  gboolean has_maximum_size;
  guint64 maximum_size;
  GChecksumType algorithm;
  const gchar *expected_digest;
  gboolean require_exact_size; /* Use maximum_size as the required length. */
} MeshNetValidation;

G_END_DECLS
