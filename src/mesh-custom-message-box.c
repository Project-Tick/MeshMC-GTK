#include "mesh-dialogs.h"

AdwAlertDialog *
mesh_custom_message_box_new (const gchar *title, const gchar *text, gboolean markup)
{
  AdwAlertDialog *dialog = ADW_ALERT_DIALOG (adw_alert_dialog_new (title, NULL));
  GtkWidget *label = gtk_label_new (NULL);
  gtk_label_set_wrap (GTK_LABEL (label), TRUE);
  gtk_label_set_wrap_mode (GTK_LABEL (label), PANGO_WRAP_WORD_CHAR);
  gtk_label_set_selectable (GTK_LABEL (label), TRUE);
  gtk_label_set_xalign (GTK_LABEL (label), 0.0f);
  if (markup)
    gtk_label_set_markup (GTK_LABEL (label), text ? text : "");
  else
    gtk_label_set_text (GTK_LABEL (label), text ? text : "");
  GtkWidget *scroller = gtk_scrolled_window_new ();
  gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (scroller), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  gtk_scrolled_window_set_max_content_height (GTK_SCROLLED_WINDOW (scroller), 350);
  gtk_scrolled_window_set_propagate_natural_height (GTK_SCROLLED_WINDOW (scroller), TRUE);
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scroller), label);
  adw_alert_dialog_set_extra_child (dialog, scroller);
  return dialog;
}

void
mesh_custom_message_box_show (GtkWidget *parent, const gchar *title, const gchar *text)
{
  AdwAlertDialog *dialog = mesh_custom_message_box_new (title, text, FALSE);
  adw_alert_dialog_add_response (dialog, "ok", mesh_tr ("OK"));
  adw_alert_dialog_set_default_response (dialog, "ok");
  adw_alert_dialog_set_close_response (dialog, "ok");
  adw_dialog_present (ADW_DIALOG (dialog), parent);
}
