#pragma once
#include "mesh-imgur-upload.h"

/* Run after the screenshots were uploaded. Keys remain private to the action. */
MeshImgurAction *mesh_imgur_album_new (SoupSession *session, const MeshImgurOptions *options, GPtrArray *shots);
GBytes *mesh_imgur_album_form (GPtrArray *shots, GError **error);
