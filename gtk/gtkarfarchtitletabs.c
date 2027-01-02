/* arf-arch: a program may make a tab bar its window's title row, with the window
 * controls in the bar (Ghostty with gtk-titlebar-style = tabs). The bar then lies
 * in a window handle, but its tabs take every drag to reorder themselves, and they
 * fill the bar: nothing is left to take the window by. A single tab has no order
 * to change, so a drag that starts on it moves the window, as on a title.
 *
 * Nothing else changes. With two or more tabs a drag on a tab reorders it; a bar
 * without window controls (a tab bar below a header bar) is left alone; buttons,
 * a tab's close button among them, are left alone; clicks and double clicks are
 * never claimed.
 *
 * libadwaita is not linked: its widgets are known by their type names and asked
 * through their properties. Only public GTK API is used here.
 */

#include "config.h"

#include "gtkarfarchtitletabsprivate.h"

#include "gtkbutton.h"
#include "gtkdragsource.h"
#include "gtkeventcontroller.h"
#include "gtkgesturedrag.h"
#include "gtkgesturesingle.h"
#include "gtknative.h"
#include "gtkwindow.h"
#include "gtkwindowcontrols.h"

/* TRUE if window controls are shown somewhere in @widget: this bar is the title row.
 * A program may keep hidden controls in a tab bar that is not (Ghostty's native style),
 * and empty ones are hidden while their box is shown, so the box is what counts.
 */
static gboolean
has_window_controls (GtkWidget *widget)
{
  GtkWidget *child;

  if (GTK_IS_WINDOW_CONTROLS (widget))
    return gtk_widget_get_mapped (gtk_widget_get_parent (widget));

  for (child = gtk_widget_get_first_child (widget); child; child = gtk_widget_get_next_sibling (child))
    if (has_window_controls (child))
      return TRUE;

  return FALSE;
}

/* TRUE if (@x, @y) of @handle is on the only tab of a title row. */
static gboolean
on_only_title_tab (GtkWidget *handle,
                   double     x,
                   double     y)
{
  GtkWidget *widget;
  gboolean in_tabs = FALSE;

  for (widget = gtk_widget_pick (handle, x, y, GTK_PICK_DEFAULT);
       widget && widget != handle;
       widget = gtk_widget_get_parent (widget))
    {
      const char *type = G_OBJECT_TYPE_NAME (widget);

      if (GTK_IS_BUTTON (widget))
        return FALSE;

      if (g_str_equal (type, "AdwTabBox"))
        in_tabs = TRUE;
      else if (g_str_equal (type, "AdwTabBar"))
        {
          GObject *view = NULL;
          int pages = 0;

          if (!in_tabs || !has_window_controls (widget))
            return FALSE;

          g_object_get (widget, "view", &view, NULL);
          if (view)
            {
              g_object_get (view, "n-pages", &pages, NULL);
              g_object_unref (view);
            }

          return pages == 1;
        }
    }

  return FALSE;
}

static void
drag_begin_cb (GtkGestureDrag *gesture,
               double          x,
               double          y,
               GtkWidget      *handle)
{
  if (!on_only_title_tab (handle, x, y))
    gtk_gesture_set_state (GTK_GESTURE (gesture), GTK_EVENT_SEQUENCE_DENIED);
}

/* The same move GtkWindowHandle starts for the rest of the row. */
static void
drag_update_cb (GtkGestureDrag *gesture,
                double          offset_x,
                double          offset_y,
                GtkWidget      *handle)
{
  double x, y, native_x, native_y;
  graphene_point_t p;
  GtkNative *native;
  GdkSurface *surface;

  if (!gtk_drag_check_threshold (handle, 0, 0, offset_x, offset_y))
    return;

  /* Claimed on the way down: the tab box never gets to start its reordering. */
  gtk_gesture_set_state (GTK_GESTURE (gesture), GTK_EVENT_SEQUENCE_CLAIMED);
  gtk_gesture_drag_get_start_point (gesture, &x, &y);

  native = gtk_widget_get_native (handle);
  if (!gtk_widget_compute_point (handle, GTK_WIDGET (native),
                                 &GRAPHENE_POINT_INIT (x, y), &p))
    graphene_point_init (&p, x, y);

  gtk_native_get_surface_transform (native, &native_x, &native_y);
  p.x += native_x;
  p.y += native_y;

  if (GTK_IS_WINDOW (native))
    gtk_window_unfullscreen (GTK_WINDOW (native));

  surface = gtk_native_get_surface (native);
  if (GDK_IS_TOPLEVEL (surface))
    gdk_toplevel_begin_move (GDK_TOPLEVEL (surface),
                             gtk_gesture_get_device (GTK_GESTURE (gesture)),
                             gtk_gesture_single_get_current_button (GTK_GESTURE_SINGLE (gesture)),
                             p.x, p.y,
                             gtk_event_controller_get_current_event_time (GTK_EVENT_CONTROLLER (gesture)));

  gtk_event_controller_reset (GTK_EVENT_CONTROLLER (gesture));
}

void
gtk_arf_arch_title_tabs_attach (GtkWidget *handle)
{
  GtkGesture *drag = gtk_gesture_drag_new ();

  gtk_event_controller_set_propagation_phase (GTK_EVENT_CONTROLLER (drag), GTK_PHASE_CAPTURE);
  g_signal_connect (drag, "drag-begin", G_CALLBACK (drag_begin_cb), handle);
  g_signal_connect (drag, "drag-update", G_CALLBACK (drag_update_cb), handle);
  gtk_widget_add_controller (handle, GTK_EVENT_CONTROLLER (drag));
}
