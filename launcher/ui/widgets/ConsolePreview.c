#include "translations/POTranslator.h"
#include "ui/Widgets.h"

GtkWidget *
mesh_console_preview_new (void)
{
  GtkWidget *preview = mesh_log_view_new ();
  g_autoptr (MeshLogModel) model = mesh_log_model_new ();
  mesh_log_view_set_model (preview, model);
  mesh_console_preview_refresh (preview);
  return preview;
}

void
mesh_console_preview_refresh (GtkWidget *preview)
{
  static const struct
  {
    MeshLogLevel level;
    const gchar *message;
  } samples[] = {
    { MESH_LOG_LAUNCHER, "Launcher: preparing the instance..." },
    { MESH_LOG_MESSAGE, "[Test/INFO] A harmless message..." },
    { MESH_LOG_DEBUG, "[Test/DEBUG] Details for the curious." },
    { MESH_LOG_WARNING, "[Something/WARN] A not so spooky warning." },
    { MESH_LOG_ERROR, "[Something/ERROR] A spooky error!" },
    { MESH_LOG_FATAL, "[Something/FATAL] The game crashed." },
  };
  MeshLogModel *model = mesh_log_view_model (preview);
  mesh_log_model_clear (model);
  for (guint i = 0; i < G_N_ELEMENTS (samples); ++i)
    mesh_log_model_append (model, samples[i].level, mesh_tr_context ("ConsolePreview|", samples[i].message));
}
