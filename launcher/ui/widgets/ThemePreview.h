#pragma once

#include <gtk/gtk.h>
#include "Colors.h"

G_BEGIN_DECLS

typedef struct
{
    MeshColor window, window_text, outline, title;
    MeshColor base, text, highlight, highlighted_text;
    MeshColor button, button_text, link;
} MeshThemePreviewPalette;

/* Create a drawing area with a copy of the palette and a natural size of 132 × 84. */
GtkWidget *mesh_theme_preview_new(const MeshThemePreviewPalette *palette);

G_END_DECLS
