/* arf-arch: with org.arf-arch.look accent-mode 'look' the highlight turns through
 * the hues, on the clock the whole desktop shares (arf_arch_look_clock.h).
 *
 * This runs in every GTK program, so it takes nothing for granted. Without the
 * schema, or with any other mode, GTK is as it was. There is one timer per
 * display, and only while the mode is 'look', a window of the program is mapped
 * and not suspended, and the screen is not known to be locked or blanked.
 * ARF_ARCH_NO_ACCENT=1 switches it off for one program. Everything here runs on
 * GTK's main thread.
 *
 * The colour goes in at settings priority: it beats the themes and libadwaita,
 * and a program's own CSS at application priority, like the person's gtk.css,
 * beats it.
 *
 * A step restyles the windows once. It starts no CSS transition: a hue step is too
 * small to see, and a fade of it in every program every two seconds would cost a
 * tenth of all frames (paint() and gtk_arf_arch_accent_absorbing()).
 *
 * G_MESSAGES_DEBUG=arf-arch-accent tells what it does.
 */

#include "config.h"

#include "gtkarfarchaccentprivate.h"

#include "gtkcssnodeprivate.h"
#include "gtkcssprovider.h"
#include "gtksettings.h"
#include "gtkstyleprovider.h"
#include "gtkwidgetprivate.h"
#include "gtkwindow.h"

#include "arf_arch_look_clock.h"

#define SCHEMA "org.arf-arch.look"
#define DOMAIN "arf-arch-accent"
#define STEP_MIN_MS 2000
#define STEP_MAX_MS 60000
#define BATTERY_STEP_MS 8000

#define debug(...) g_log (DOMAIN, G_LOG_LEVEL_DEBUG, __VA_ARGS__)

typedef struct
{
  GdkDisplay *display;          /* we are its data */
  GSettings *look;
  GSettings *part;
  GtkCssProvider *provider;     /* set while our colour is shown */
  guint32 colour;
  guint timer;
  gboolean held;                /* a colour that does not move has been taken */

  /* watched only once the mode was 'look' */
  GCancellable *watching;
  GtkSettings *gtk_settings;
  GPowerProfileMonitor *power;
  GDBusConnection *session;
  GDBusConnection *system;
  guint screen_saver_id;
  guint upower_id;
  gboolean locked;
  gboolean on_battery;
} Accent;

static void accent_update (Accent *self);

static const char *
boot_id (void)
{
  static char *id;

  if (id == NULL)
    {
      if (g_file_get_contents ("/proc/sys/kernel/random/boot_id", &id, NULL, NULL))
        g_strstrip (id);
      else
        id = g_strdup ("");
    }

  return id;
}

/* A key that is missing would end the program, so every one is looked for. */
static gboolean
schema_is_there (void)
{
  static const char *const keys[] = {
    "accent-mode", "accent-lightness", "accent-chroma", "accent-step-ms",
    "accent-on-battery", "turn-seconds", "direction", "start-hue",
    "clock-anchor", "chroma-scale", "lightness-scale", NULL
  };
  static const char *const part_keys[] = {
    "rate", "hue-offset", "chroma-scale", "lightness-scale", NULL
  };
  static const struct { const char *id; const char *const *keys; } wanted[] = {
    { SCHEMA, keys }, { SCHEMA ".accent", part_keys }
  };
  GSettingsSchemaSource *source = g_settings_schema_source_get_default ();
  gsize i, k;

  if (source == NULL)
    return FALSE;

  for (i = 0; i < G_N_ELEMENTS (wanted); i++)
    {
      GSettingsSchema *schema = g_settings_schema_source_lookup (source, wanted[i].id, TRUE);
      gboolean whole = schema != NULL;

      for (k = 0; whole && wanted[i].keys[k] != NULL; k++)
        whole = g_settings_schema_has_key (schema, wanted[i].keys[k]);

      g_clear_pointer (&schema, g_settings_schema_unref);
      if (!whole)
        return FALSE;
    }

  return TRUE;
}

static gboolean absorbing;

gboolean
gtk_arf_arch_accent_absorbing (void)
{
  return absorbing;
}

static gboolean
window_is_seen (GtkWindow  *window,
                GdkDisplay *display)
{
  return gtk_widget_get_display (GTK_WIDGET (window)) == display &&
         gtk_widget_get_mapped (GTK_WIDGET (window)) &&
         !gtk_window_is_suspended (window);
}

/* Brings the styles of the windows on screen up to date, now and not at the next frame. */
static void
validate_windows (GdkDisplay *display)
{
  GListModel *windows = gtk_window_get_toplevels ();
  guint i;

  for (i = 0; i < g_list_model_get_n_items (windows); i++)
    {
      GtkWindow *window = g_list_model_get_item (windows, i);

      if (window_is_seen (window, display))
        gtk_css_node_validate (gtk_widget_get_css_node (GTK_WIDGET (window)));
      g_object_unref (window);
    }
}

static gboolean
has_window_to_paint (GdkDisplay *display)
{
  GListModel *windows = gtk_window_get_toplevels ();
  guint i, n = g_list_model_get_n_items (windows);

  for (i = 0; i < n; i++)
    {
      GtkWindow *window = g_list_model_get_item (windows, i);
      gboolean seen = window_is_seen (window, display);

      g_object_unref (window);
      if (seen)
        return TRUE;
    }

  return FALSE;
}

static gboolean
may_move (GtkSettings *settings)
{
  GtkReducedMotion motion;
  gboolean animations;

  g_object_get (settings,
                "gtk-enable-animations", &animations,
                "gtk-interface-reduced-motion", &motion,
                NULL);

  return animations && motion != GTK_REDUCED_MOTION_REDUCE;
}

static void
stop_timer (Accent *self)
{
  if (self->timer != 0)
    debug ("no timer");
  g_clear_handle_id (&self->timer, g_source_remove);
}

static void
take_colour_away (Accent *self)
{
  if (self->provider == NULL)
    return;

  gtk_style_context_remove_provider_for_display (self->display,
                                                 GTK_STYLE_PROVIDER (self->provider));
  g_clear_object (&self->provider);
  debug ("the colour is the theme's again");
}

static guint32
colour_at (Accent *self, gint64 t)
{
  struct am_look look = { 0 };
  char *direction, *anchor_boot;
  gint64 t0, g0;
  double hue, lightness, chroma;

  direction = g_settings_get_string (self->look, "direction");
  g_settings_get (self->look, "clock-anchor", "(sxx)", &anchor_boot, &t0, &g0);

  look.turn_seconds = g_settings_get_uint (self->look, "turn-seconds");
  look.backward = g_str_equal (direction, "backward");
  look.anchor.boot = anchor_boot;
  look.anchor.t0 = t0;
  look.anchor.g0 = g0;
  look.rate = am_look_milli (g_settings_get_double (self->part, "rate"), 0, 40);
  look.start = am_look_milli (g_settings_get_double (self->look, "start-hue"), 0, 360);
  look.offset = am_look_milli (g_settings_get_double (self->part, "hue-offset"), -360, 360);

  hue = am_look_hue (&look, t, boot_id ()) / 1000.0;
  lightness = am_look_scaled (g_settings_get_double (self->look, "accent-lightness"),
                              g_settings_get_double (self->look, "lightness-scale"),
                              g_settings_get_double (self->part, "lightness-scale"),
                              0.40, 0.55);
  chroma = am_look_scaled (g_settings_get_double (self->look, "accent-chroma"),
                           g_settings_get_double (self->look, "chroma-scale"),
                           g_settings_get_double (self->part, "chroma-scale"),
                           0.04, 0.15);

  g_free (direction);
  g_free (anchor_boot);

  return am_look_rgb (lightness, chroma, hue);
}

static void
paint (Accent *self, gint64 t)
{
  guint32 colour = colour_at (self, t);
  char *css;

  if (self->provider != NULL && colour == self->colour)
    return;

  self->colour = colour;

  /* libadwaita defines the same four names; accent_color is its rule, dark
   * enough on light windows and light enough on dark ones */
  css = g_strdup_printf (
      "@define-color accent_bg_color #%06x;\n"
      "@define-color accent_fg_color white;\n"
      "@define-color accent_color oklab(from @accent_bg_color min(l, 0.5) a b);\n"
      ":root {\n"
      "  --accent-bg-color: @accent_bg_color;\n"
      "  --accent-color: oklab(from var(--accent-bg-color) var(--standalone-color-oklab, min(l, 0.5) a b));\n"
      "}\n"
      "@media (prefers-color-scheme: dark) {\n"
      "  @define-color accent_color oklab(from @accent_bg_color max(l, 0.85) a b);\n"
      "  :root {\n"
      "    --accent-color: oklab(from var(--accent-bg-color) var(--standalone-color-oklab, max(l, 0.85) a b));\n"
      "  }\n"
      "}\n",
      colour);

  /* First whatever is waiting for the next frame, so that it animates as it always
   * would. Then our change and the restyle it causes, both inside this function,
   * with no new transitions. Nothing else can happen in between: this is GTK's
   * main thread. A widget that is not on screen now takes the colour later, as
   * any other change. */
  validate_windows (self->display);
  absorbing = TRUE;

  if (self->provider == NULL)
    {
      GtkSettings *settings = gtk_settings_get_for_display (self->display);

      self->provider = gtk_css_provider_new ();
      g_object_bind_property (settings, "gtk-interface-color-scheme",
                              self->provider, "prefers-color-scheme",
                              G_BINDING_SYNC_CREATE);
      gtk_css_provider_load_from_string (self->provider, css);
      gtk_style_context_add_provider_for_display (self->display,
                                                  GTK_STYLE_PROVIDER (self->provider),
                                                  GTK_STYLE_PROVIDER_PRIORITY_SETTINGS);
    }
  else
    gtk_css_provider_load_from_string (self->provider, css);

  validate_windows (self->display);
  absorbing = FALSE;

  g_free (css);
  debug ("colour #%06x for %" G_GINT64_FORMAT, colour, t);
}

static void
on_state_changed (Accent *self)
{
  accent_update (self);
}

static void
on_screen_saver (GDBusConnection *connection,
                 const char      *sender,
                 const char      *path,
                 const char      *interface,
                 const char      *signal,
                 GVariant        *parameters,
                 gpointer         data)
{
  Accent *self = data;

  if (!g_variant_is_of_type (parameters, G_VARIANT_TYPE ("(b)")))
    return;

  g_variant_get (parameters, "(b)", &self->locked);
  accent_update (self);
}

static void
on_screen_saver_asked (GObject      *source,
                       GAsyncResult *result,
                       gpointer      data)
{
  GVariant *reply = g_dbus_connection_call_finish (G_DBUS_CONNECTION (source), result, NULL);
  Accent *self = data;

  /* no screen saver, or cancelled, and then @self may be gone */
  if (reply == NULL)
    return;

  g_variant_get (reply, "(b)", &self->locked);
  g_variant_unref (reply);
  accent_update (self);
}

static void
on_session_bus (GObject      *source,
                GAsyncResult *result,
                gpointer      data)
{
  GDBusConnection *bus = g_bus_get_finish (result, NULL);
  Accent *self = data;

  if (bus == NULL)
    return;

  self->session = bus;
  self->screen_saver_id =
      g_dbus_connection_signal_subscribe (bus, "org.gnome.ScreenSaver",
                                          "org.gnome.ScreenSaver", "ActiveChanged",
                                          "/org/gnome/ScreenSaver", NULL,
                                          G_DBUS_SIGNAL_FLAGS_NONE,
                                          on_screen_saver, self, NULL);
  g_dbus_connection_call (bus, "org.gnome.ScreenSaver", "/org/gnome/ScreenSaver",
                          "org.gnome.ScreenSaver", "GetActive", NULL,
                          G_VARIANT_TYPE ("(b)"), G_DBUS_CALL_FLAGS_NO_AUTO_START,
                          -1, self->watching, on_screen_saver_asked, self);
}

static void
on_upower_changed (GDBusConnection *connection,
                   const char      *sender,
                   const char      *path,
                   const char      *interface,
                   const char      *signal,
                   GVariant        *parameters,
                   gpointer         data)
{
  Accent *self = data;
  GVariant *changed;
  gboolean on_battery;

  if (!g_variant_is_of_type (parameters, G_VARIANT_TYPE ("(sa{sv}as)")))
    return;

  changed = g_variant_get_child_value (parameters, 1);
  if (g_variant_lookup (changed, "OnBattery", "b", &on_battery))
    {
      self->on_battery = on_battery;
      accent_update (self);
    }
  g_variant_unref (changed);
}

static void
on_upower_asked (GObject      *source,
                 GAsyncResult *result,
                 gpointer      data)
{
  GVariant *reply = g_dbus_connection_call_finish (G_DBUS_CONNECTION (source), result, NULL);
  GVariant *value;
  Accent *self = data;

  if (reply == NULL)
    return;

  g_variant_get (reply, "(v)", &value);
  if (g_variant_is_of_type (value, G_VARIANT_TYPE_BOOLEAN))
    {
      self->on_battery = g_variant_get_boolean (value);
      accent_update (self);
    }
  g_variant_unref (value);
  g_variant_unref (reply);
}

static void
on_system_bus (GObject      *source,
               GAsyncResult *result,
               gpointer      data)
{
  GDBusConnection *bus = g_bus_get_finish (result, NULL);
  Accent *self = data;

  if (bus == NULL)
    return;

  self->system = bus;
  self->upower_id =
      g_dbus_connection_signal_subscribe (bus, "org.freedesktop.UPower",
                                          "org.freedesktop.DBus.Properties", "PropertiesChanged",
                                          "/org/freedesktop/UPower", "org.freedesktop.UPower",
                                          G_DBUS_SIGNAL_FLAGS_NONE,
                                          on_upower_changed, self, NULL);
  g_dbus_connection_call (bus, "org.freedesktop.UPower", "/org/freedesktop/UPower",
                          "org.freedesktop.DBus.Properties", "Get",
                          g_variant_new ("(ss)", "org.freedesktop.UPower", "OnBattery"),
                          G_VARIANT_TYPE ("(v)"), G_DBUS_CALL_FLAGS_NO_AUTO_START,
                          -1, self->watching, on_upower_asked, self);
}

static void
watch (Accent *self)
{
  if (self->watching != NULL)
    return;

  self->watching = g_cancellable_new ();

  self->gtk_settings = gtk_settings_get_for_display (self->display);
  g_signal_connect_swapped (self->gtk_settings, "notify::gtk-enable-animations",
                            G_CALLBACK (on_state_changed), self);
  g_signal_connect_swapped (self->gtk_settings, "notify::gtk-interface-reduced-motion",
                            G_CALLBACK (on_state_changed), self);

  self->power = g_power_profile_monitor_dup_default ();
  g_signal_connect_swapped (self->power, "notify::power-saver-enabled",
                            G_CALLBACK (on_state_changed), self);

  g_bus_get (G_BUS_TYPE_SESSION, self->watching, on_session_bus, self);
  g_bus_get (G_BUS_TYPE_SYSTEM, self->watching, on_system_bus, self);
}

static void
unwatch (Accent *self)
{
  if (self->watching == NULL)
    return;

  g_cancellable_cancel (self->watching);
  g_clear_object (&self->watching);

  g_signal_handlers_disconnect_by_data (self->gtk_settings, self);
  g_signal_handlers_disconnect_by_data (self->power, self);
  g_clear_object (&self->power);

  if (self->screen_saver_id != 0)
    g_dbus_connection_signal_unsubscribe (self->session, self->screen_saver_id);
  if (self->upower_id != 0)
    g_dbus_connection_signal_unsubscribe (self->system, self->upower_id);
  self->screen_saver_id = 0;
  self->upower_id = 0;
  g_clear_object (&self->session);
  g_clear_object (&self->system);
  self->locked = FALSE;
  self->on_battery = FALSE;
}

static gboolean
on_step (gpointer data)
{
  Accent *self = data;

  self->timer = 0;
  accent_update (self);

  return G_SOURCE_REMOVE;
}

/* Says what there should be now: a colour or none, a timer or none. */
static void
accent_update (Accent *self)
{
  char *mode, *battery;
  gboolean still;
  gint64 now, start;
  guint step;

  g_clear_handle_id (&self->timer, g_source_remove);

  mode = g_settings_get_string (self->look, "accent-mode");
  if (!g_str_equal (mode, "look"))
    {
      g_free (mode);
      unwatch (self);
      take_colour_away (self);
      return;
    }
  g_free (mode);

  if (!has_window_to_paint (self->display))
    {
      debug ("no timer: no window to paint");
      return;
    }

  watch (self);
  if (self->locked)
    {
      debug ("no timer: the screen is locked or off");
      return;
    }

  battery = g_settings_get_string (self->look, "accent-on-battery");
  still = g_power_profile_monitor_get_power_saver_enabled (self->power) ||
          !may_move (self->gtk_settings) ||
          (self->on_battery && g_str_equal (battery, "freeze")) ||
          g_settings_get_uint (self->look, "turn-seconds") == 0 ||
          g_settings_get_double (self->part, "rate") == 0;
  step = CLAMP (g_settings_get_uint (self->look, "accent-step-ms"), STEP_MIN_MS, STEP_MAX_MS);
  if (self->on_battery && g_str_equal (battery, "slow"))
    step = MAX (step, BATTERY_STEP_MS);
  g_free (battery);

  now = g_get_monotonic_time ();

  if (still)
    {
      /* taken once, then held */
      if (!self->held || self->provider == NULL)
        paint (self, now);
      self->held = TRUE;
      debug ("no timer: the colour stands");
      return;
    }

  self->held = FALSE;
  start = am_look_step_start (now, step);
  paint (self, start);
  self->timer = g_timeout_add ((guint) ((start + step * G_GINT64_CONSTANT (1000) - now) / 1000 + 1),
                               on_step, self);
  g_source_set_name_by_id (self->timer, "[gtk] arf-arch accent step");
}

static void
on_look_changed (Accent *self)
{
  self->held = FALSE;
  accent_update (self);
}

static void
accent_free (gpointer data)
{
  Accent *self = data;

  stop_timer (self);
  unwatch (self);
  g_signal_handlers_disconnect_by_data (self->look, self);
  g_signal_handlers_disconnect_by_data (self->part, self);
  g_clear_object (&self->look);
  g_clear_object (&self->part);
  g_clear_object (&self->provider);
  g_free (self);
}

void
gtk_arf_arch_accent_window_changed (GtkWidget *window)
{
  static int usable = -1;
  static GQuark quark;
  GdkDisplay *display;
  Accent *self;

  if (usable < 0)
    {
      usable = g_strcmp0 (g_getenv ("ARF_ARCH_NO_ACCENT"), "1") != 0 && schema_is_there ();
      quark = g_quark_from_static_string ("gtk-arf-arch-accent");
    }
  if (!usable)
    return;

  display = gtk_widget_get_display (window);
  self = g_object_get_qdata (G_OBJECT (display), quark);
  if (self == NULL)
    {
      if (!gtk_widget_get_mapped (window))
        return;

      self = g_new0 (Accent, 1);
      self->display = display;
      self->look = g_settings_new (SCHEMA);
      self->part = g_settings_new (SCHEMA ".accent");
      g_signal_connect_swapped (self->look, "changed", G_CALLBACK (on_look_changed), self);
      g_signal_connect_swapped (self->part, "changed", G_CALLBACK (on_look_changed), self);
      g_object_set_qdata_full (G_OBJECT (display), quark, self, accent_free);
    }

  accent_update (self);
}
