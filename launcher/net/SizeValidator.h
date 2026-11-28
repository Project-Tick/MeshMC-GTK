#pragma once

#include "net/Validator.h"

static inline gboolean mesh_net_validate_maximum_size(guint64 actual, guint64 maximum, GError **error)
{
    if (actual <= maximum)
        return TRUE;
    g_set_error(error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA,
                "Download exceeds the limit of %" G_GUINT64_FORMAT " bytes", maximum);
    return FALSE;
}
