#pragma once

#include "net/Validator.h"

static inline gboolean mesh_net_validate_digest(GChecksum *sum, const gchar *expected, GError **error)
{
    if (!expected || g_ascii_strcasecmp(g_checksum_get_string(sum), expected) == 0)
        return TRUE;
    g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Downloaded file checksum does not match");
    return FALSE;
}
