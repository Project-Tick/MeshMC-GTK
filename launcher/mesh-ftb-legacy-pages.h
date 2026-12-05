#pragma once

#include "mesh-pack-helpers.h"
#include "mesh-pack-browser-page.h"

void mesh_ftb_list_model_add (GListStore *rows, GPtrArray *packs);
gint mesh_ftb_list_model_compare (gconstpointer left, gconstpointer right, gpointer sort);
