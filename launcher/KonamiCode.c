#include "KonamiCode.h"

gboolean mesh_konami_code_feed(guint *progress, guint keyval)
{
    static const guint keys[] = {GDK_KEY_Up, GDK_KEY_Up, GDK_KEY_Down, GDK_KEY_Down, GDK_KEY_Left,
                                 GDK_KEY_Right, GDK_KEY_Left, GDK_KEY_Right, GDK_KEY_B, GDK_KEY_A};
    if (*progress >= G_N_ELEMENTS(keys) || gdk_keyval_to_upper(keyval) != keys[*progress])
    {
        *progress = 0;
        return FALSE;
    }
    if (++*progress == G_N_ELEMENTS(keys))
    {
        *progress = 0;
        return TRUE;
    }
    return FALSE;
}

typedef struct
{
    MeshKonamiTriggered triggered;
    gpointer data;
    GDestroyNotify destroy;
    guint progress;
} KonamiBinding;

static void binding_free(gpointer data, GClosure *closure)
{
    (void)closure;
    KonamiBinding *binding = data;
    if (binding->destroy)
        binding->destroy(binding->data);
    g_free(binding);
}

static gboolean key_pressed(GtkEventControllerKey *controller, guint keyval, guint keycode,
                             GdkModifierType state, gpointer data)
{
    (void)controller;
    (void)keycode;
    (void)state;
    KonamiBinding *binding = data;
    if (mesh_konami_code_feed(&binding->progress, keyval))
        binding->triggered(binding->data);
    return FALSE;
}

GtkEventController *mesh_konami_code_attach(GtkWidget *widget, MeshKonamiTriggered triggered,
                                            gpointer data, GDestroyNotify destroy)
{
    g_return_val_if_fail(GTK_IS_WIDGET(widget) && triggered, NULL);
    KonamiBinding *binding = g_new0(KonamiBinding, 1);
    binding->triggered = triggered;
    binding->data = data;
    binding->destroy = destroy;
    GtkEventController *controller = gtk_event_controller_key_new();
    gtk_event_controller_set_propagation_phase(controller, GTK_PHASE_CAPTURE);
    g_signal_connect_data(controller, "key-pressed", G_CALLBACK(key_pressed), binding, binding_free, 0);
    gtk_widget_add_controller(widget, controller);
    return controller;
}
