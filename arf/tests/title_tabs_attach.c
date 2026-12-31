/* Whether the GtkWindowHandle of the library this runs against attaches the gesture of patch 3:
 * a drag gesture that acts before the widgets inside. GTK's own handle has one in the bubble
 * phase only. Run by test_title_tabs.py with the built library.
 */

int
main (void)
{
  GtkWidget *handle;
  GListModel *controllers;
  int n = 0;

  gtk_init ();
  handle = g_object_ref_sink (gtk_window_handle_new ());
  controllers = gtk_widget_observe_controllers (handle);
  for (guint i = 0; i < g_list_model_get_n_items (controllers); i++)
    {
      GtkEventController *controller = g_list_model_get_item (controllers, i);

      n += GTK_IS_GESTURE_DRAG (controller) &&
           gtk_event_controller_get_propagation_phase (controller) == GTK_PHASE_CAPTURE;
      g_object_unref (controller);
    }
  g_print ("%s the built GtkWindowHandle attaches the gesture to itself\nEND\n", n == 1 ? "PASS" : "FAIL");

  return 0;
}
