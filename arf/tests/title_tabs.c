/* Which places of a title row would move the window, asked of the patch's own file
 * (gtk/gtkarfarchtitletabs.c, included here, so that its static functions can be called).
 * The rows are plain widgets: the patch knows libadwaita's by their type names and asks them
 * through properties, so types of those names stand in for them. Run by test_title_tabs.py.
 */

#include "gtkarfarchtitletabs.c"

/* AdwTabView: only its number of pages is asked for. */
typedef struct { GObject parent; int n_pages; } AdwTabView;
typedef struct { GObjectClass parent; } AdwTabViewClass;
static GType adw_tab_view_get_type (void);
G_DEFINE_TYPE (AdwTabView, adw_tab_view, G_TYPE_OBJECT)

static void
view_get (GObject *object, guint id, GValue *value, GParamSpec *pspec)
{
  g_value_set_int (value, ((AdwTabView *) object)->n_pages);
}

static void adw_tab_view_init (AdwTabView *self) {}

static void
adw_tab_view_class_init (AdwTabViewClass *klass)
{
  G_OBJECT_CLASS (klass)->get_property = view_get;
  g_object_class_install_property (G_OBJECT_CLASS (klass), 1,
                                   g_param_spec_int ("n-pages", NULL, NULL, 0, G_MAXINT, 0, G_PARAM_READABLE));
}

typedef struct { GtkBox parent; GObject *view; } AdwTabBar;
typedef struct { GtkBoxClass parent; } AdwTabBarClass;
static GType adw_tab_bar_get_type (void);
G_DEFINE_TYPE (AdwTabBar, adw_tab_bar, GTK_TYPE_BOX)

static void
bar_get (GObject *object, guint id, GValue *value, GParamSpec *pspec)
{
  g_value_set_object (value, ((AdwTabBar *) object)->view);
}

static void adw_tab_bar_init (AdwTabBar *self) {}

static void
adw_tab_bar_class_init (AdwTabBarClass *klass)
{
  G_OBJECT_CLASS (klass)->get_property = bar_get;
  g_object_class_install_property (G_OBJECT_CLASS (klass), 1,
                                   g_param_spec_object ("view", NULL, NULL, G_TYPE_OBJECT, G_PARAM_READABLE));
}

typedef struct { GtkBox parent; } AdwTabBox;
typedef struct { GtkBoxClass parent; } AdwTabBoxClass;
static GType adw_tab_box_get_type (void);
G_DEFINE_TYPE (AdwTabBox, adw_tab_box, GTK_TYPE_BOX)
static void adw_tab_box_init (AdwTabBox *self) {}
static void adw_tab_box_class_init (AdwTabBoxClass *klass) {}

enum controls { SHOWN, NONE, HIDDEN };

typedef struct {
  GtkWidget *window, *handle, *tab, *close, *button;
} Row;

static void
settle (void)
{
  gint64 until = g_get_monotonic_time () + G_USEC_PER_SEC / 2;

  while (g_get_monotonic_time () < until)
    if (!g_main_context_iteration (NULL, FALSE))
      g_usleep (2000);
}

/* A window whose title row is a tab bar: the tabs, a button, and the window controls. */
static Row
row_new (GType bar_type, GType box_type, int pages, gboolean with_view, enum controls controls)
{
  Row row;
  GtkWidget *bar, *box, *tab, *end;

  row.window = gtk_window_new ();
  row.handle = gtk_window_handle_new ();
  bar = g_object_new (bar_type, "orientation", GTK_ORIENTATION_HORIZONTAL, NULL);
  box = g_object_new (box_type, "orientation", GTK_ORIENTATION_HORIZONTAL, "hexpand", TRUE, NULL);
  tab = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 0);
  row.tab = gtk_label_new ("a tab of the row");
  gtk_widget_set_hexpand (row.tab, TRUE);
  row.close = gtk_button_new_with_label ("x");
  row.button = gtk_button_new_with_label ("new tab");
  gtk_box_append (GTK_BOX (tab), row.tab);
  gtk_box_append (GTK_BOX (tab), row.close);
  gtk_box_append (GTK_BOX (box), tab);
  gtk_widget_set_hexpand (tab, TRUE);
  gtk_box_append (GTK_BOX (bar), box);
  gtk_box_append (GTK_BOX (bar), row.button);
  if (controls != NONE)
    {
      end = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 0);
      gtk_box_append (GTK_BOX (end), gtk_window_controls_new (GTK_PACK_END));
      gtk_widget_set_visible (end, controls == SHOWN);
      gtk_box_append (GTK_BOX (bar), end);
    }
  if (with_view && bar_type == adw_tab_bar_get_type ())
    {
      AdwTabView *view = g_object_new (adw_tab_view_get_type (), NULL);

      view->n_pages = pages;
      ((AdwTabBar *) bar)->view = G_OBJECT (view);
    }
  gtk_window_handle_set_child (GTK_WINDOW_HANDLE (row.handle), bar);
  gtk_window_set_titlebar (GTK_WINDOW (row.window), row.handle);
  gtk_window_set_default_size (GTK_WINDOW (row.window), 600, 300);
  gtk_window_present (GTK_WINDOW (row.window));
  settle ();

  return row;
}

/* What the patch says of a drag that starts at the middle of @widget. */
static gboolean
moves_from (Row *row, GtkWidget *widget)
{
  graphene_rect_t bounds;
  double x, y;

  if (!gtk_widget_compute_bounds (widget, row->handle, &bounds) || bounds.size.width < 1)
    g_error ("the row was not laid out");
  x = bounds.origin.x + bounds.size.width / 2;
  y = bounds.origin.y + bounds.size.height / 2;
  if (!gtk_widget_is_ancestor (gtk_widget_pick (row->handle, x, y, GTK_PICK_DEFAULT), widget) &&
      gtk_widget_pick (row->handle, x, y, GTK_PICK_DEFAULT) != widget)
    g_error ("the middle of a widget is another one");

  return on_only_title_tab (row->handle, x, y);
}

static void
check (const char *name, gboolean ok)
{
  g_print ("%s %s\n", ok ? "PASS" : "FAIL", name);
}

static int
capture_drags (GtkWidget *widget)
{
  GListModel *controllers = gtk_widget_observe_controllers (widget);
  int n = 0;

  for (guint i = 0; i < g_list_model_get_n_items (controllers); i++)
    {
      GtkEventController *controller = g_list_model_get_item (controllers, i);

      n += GTK_IS_GESTURE_DRAG (controller) &&
           gtk_event_controller_get_propagation_phase (controller) == GTK_PHASE_CAPTURE;
      g_object_unref (controller);
    }
  g_object_unref (controllers);

  return n;
}

int
main (void)
{
  GType bar, box;
  GtkWidget *plain;
  Row row;
  int before;

  gtk_init ();
  bar = adw_tab_bar_get_type ();
  box = adw_tab_box_get_type ();

  plain = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 0);
  g_object_ref_sink (plain);
  before = capture_drags (plain);
  gtk_arf_arch_title_tabs_attach (plain);
  check ("attaching adds one drag gesture that acts before the widgets inside",
         before == 0 && capture_drags (plain) == 1);

  row = row_new (bar, box, 1, TRUE, SHOWN);
  check ("the only tab of a title row moves the window", moves_from (&row, row.tab));
  check ("its close button does not", !moves_from (&row, row.close));
  check ("a button beside the tabs does not", !moves_from (&row, row.button));
  gtk_window_destroy (GTK_WINDOW (row.window));

  row = row_new (bar, box, 2, TRUE, SHOWN);
  check ("with two tabs a drag on a tab is left to the tabs", !moves_from (&row, row.tab));
  gtk_window_destroy (GTK_WINDOW (row.window));

  row = row_new (bar, box, 0, TRUE, SHOWN);
  check ("a view with no page moves nothing", !moves_from (&row, row.tab));
  gtk_window_destroy (GTK_WINDOW (row.window));

  row = row_new (bar, box, 1, FALSE, SHOWN);
  check ("a bar without a view moves nothing", !moves_from (&row, row.tab));
  gtk_window_destroy (GTK_WINDOW (row.window));

  row = row_new (bar, box, 1, TRUE, NONE);
  check ("a tab bar without window controls is left alone", !moves_from (&row, row.tab));
  gtk_window_destroy (GTK_WINDOW (row.window));

  row = row_new (bar, box, 1, TRUE, HIDDEN);
  check ("so is one whose window controls are hidden", !moves_from (&row, row.tab));
  gtk_window_destroy (GTK_WINDOW (row.window));

  row = row_new (bar, GTK_TYPE_BOX, 1, TRUE, SHOWN);
  check ("what is in the bar but not in its tabs moves nothing", !moves_from (&row, row.tab));
  gtk_window_destroy (GTK_WINDOW (row.window));

  row = row_new (GTK_TYPE_BOX, box, 1, TRUE, SHOWN);
  check ("tabs outside a tab bar move nothing", !moves_from (&row, row.tab));
  gtk_window_destroy (GTK_WINDOW (row.window));

  g_print ("END\n");
  return 0;
}
