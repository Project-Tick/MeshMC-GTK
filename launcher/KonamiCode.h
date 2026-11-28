#pragma once

#include <gtk/gtk.h>

G_BEGIN_DECLS

typedef void (*MeshKonamiTriggered)(gpointer data);

gboolean mesh_konami_code_feed(guint *progress, guint keyval);
GtkEventController *mesh_konami_code_attach(GtkWidget *widget, MeshKonamiTriggered triggered,
                                            gpointer data, GDestroyNotify destroy);

G_END_DECLS
