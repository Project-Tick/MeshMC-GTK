#pragma once

#include <gio/gio.h>

G_BEGIN_DECLS

typedef struct
{
    gboolean has_maximum_size;
    guint64 maximum_size;
    GChecksumType algorithm;
    const gchar *expected_digest;
} MeshNetValidation;

G_END_DECLS
