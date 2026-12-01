#pragma once

#include "modplatform/legacy_ftb/PackHelpers.h"
#include "ui/pages/modplatform/PackBrowserPage.h"

void mesh_ftb_list_model_add (GListStore *rows, GPtrArray *packs);
gint mesh_ftb_list_model_compare (gconstpointer left, gconstpointer right, gpointer sort);
