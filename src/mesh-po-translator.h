#pragma once

#include <gio/gio.h>

typedef struct _MeshPoCatalog MeshPoCatalog;
typedef struct
{
  guint translated, fuzzy, untranslated;
} MeshPoStatistics;

MeshPoCatalog *mesh_po_catalog_parse (GBytes *bytes, GError **error);
MeshPoCatalog *mesh_po_catalog_read (const gchar *path, GError **error);
MeshPoCatalog *mesh_po_catalog_ref (MeshPoCatalog *catalog);
void mesh_po_catalog_unref (MeshPoCatalog *catalog);
guint mesh_po_catalog_size (MeshPoCatalog *catalog);
MeshPoStatistics mesh_po_catalog_statistics (MeshPoCatalog *catalog);
/* Strings are borrowed from the catalog or from the fallback arguments. */
const gchar *mesh_po_catalog_get (MeshPoCatalog *catalog, const gchar *context, const gchar *id);
const gchar *mesh_po_catalog_get_plural (MeshPoCatalog *catalog, const gchar *context, const gchar *id, const gchar *plural, guint64 count);

void mesh_translation_set_active (MeshPoCatalog *catalog);
/* Active translations stay valid on the calling thread until its first lookup after a language change. */
const gchar *mesh_tr (const gchar *id);
const gchar *mesh_tr_context (const gchar *context, const gchar *id);
/* Mark a static message ID for extraction and translate it when it is used. */
#define mesh_tr_context_noop(context, id) (id)
const gchar *mesh_tr_plural (const gchar *context, const gchar *id, const gchar *plural, guint64 count);
/* Expands gettext catalog text with the existing positional %1, %2, ... placeholders. */
gchar *mesh_tr_format (const gchar *context, const gchar *id, const gchar *const *arguments);

G_DEFINE_AUTOPTR_CLEANUP_FUNC (MeshPoCatalog, mesh_po_catalog_unref)
