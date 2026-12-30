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
 * With org.arf-arch.look style 'haze', the haze style sheet (AM_HAZE_SHEET below) is loaded
 * at the same priority, and with it the numbers that can change: the clock's hue
 * and the settings that shape the haze, as custom properties on :root. The sheet
 * holds everything else. The highlight is then the haze's own, on the same clock
 * and timer, and accent-mode is not looked at. Without the sheet file, without
 * the keys, with any other style or with ARF_ARCH_NO_HAZE=1, GTK is as it was.
 * ARF_ARCH_HAZE_CSS names another sheet file. A sheet that is empty or has an
 * error in it counts as none: neither it nor the numbers are added.
 *
 * What the person asked for comes first. With GTK_THEME set, with
 * gtk-interface-contrast 'more' or with a theme named HighContrast there is no
 * haze; the two settings are followed while the program runs.
 *
 * A step restyles the windows once. It starts no CSS transition: a hue step is too
 * small to see, and a fade of it in every program every two seconds would cost a
 * tenth of all frames (paint() and gtk_arf_arch_accent_absorbing()).
 *
 * G_MESSAGES_DEBUG=arf-arch-accent tells what it does.
 */

#include "config.h"

#include "gtkarfarchaccentprivate.h"

#include <string.h>

#include "gtkcsscustompropertypoolprivate.h"
#include "gtkcssnodeprivate.h"
#include "gtkcssprovider.h"
#include "gtkcssstyleprivate.h"
#include "gtksettings.h"
#include "gtkstyleprovider.h"
#include "gtkwidgetprivate.h"
#include "gtkwindow.h"

#include "css/gtkcssvariablevalueprivate.h"

#include "arf_arch_look_clock.h"

#define SCHEMA "org.arf-arch.look"
#define DOMAIN "arf-arch-accent"
#define STEP_MIN_MS 2000
#define STEP_MAX_MS 60000
#define BATTERY_STEP_MS 8000
#define AM_HAZE_SHEET "/usr/share/arf-arch-look/haze-gtk4.css"
#define AM_ACCENT_LIGHTNESS 0.86
#define HAZE_CHROMA_BASE 0.13
#define HAZE_GLASS_SLOPE 0.7

#define debug(...) g_log (DOMAIN, G_LOG_LEVEL_DEBUG, __VA_ARGS__)

typedef struct
{
  GdkDisplay *display;          /* we are its data */
  GSettings *look;
  GSettings *part;
  GtkCssProvider *provider;     /* set while our colour is shown */
  guint32 colour;
  guint timer;
  gboolean held;
  gint64 held_at;                /* a colour that does not move has been taken */

  GtkCssProvider *sheet;        /* read once, at the first need */
  GtkCssProvider *values;       /* set while the haze is shown */
  char *values_css;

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

static gboolean accent_usable;
static char *haze_sheet;        /* NULL: this program has no haze */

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
has_keys (const char        *id,
          const char *const *keys)
{
  GSettingsSchemaSource *source = g_settings_schema_source_get_default ();
  GSettingsSchema *schema;
  gboolean whole;
  gsize k;

  if (source == NULL)
    return FALSE;

  schema = g_settings_schema_source_lookup (source, id, TRUE);
  whole = schema != NULL;
  for (k = 0; whole && keys[k] != NULL; k++)
    whole = g_settings_schema_has_key (schema, keys[k]);
  g_clear_pointer (&schema, g_settings_schema_unref);

  return whole;
}

static gboolean
accent_schema_is_there (void)
{
  static const char *const keys[] = {
    "accent-mode", "accent-lightness", "accent-chroma", "accent-step-ms",
    "accent-on-battery", "turn-seconds", "direction", "start-hue",
    "clock-anchor", "chroma-scale", "lightness-scale", NULL
  };
  static const char *const part_keys[] = {
    "rate", "hue-offset", "chroma-scale", "lightness-scale", NULL
  };

  return has_keys (SCHEMA, keys) && has_keys (SCHEMA ".accent", part_keys);
}

static gboolean
haze_schema_is_there (void)
{
  static const char *const keys[] = {
    "style", "motion", "see-through", "corner-size", "switch-words", "label-face",
    "accent-step-ms", "accent-on-battery", "turn-seconds", "direction",
    "start-hue", "clock-anchor", "chroma-scale", NULL
  };

  return has_keys (SCHEMA, keys);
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

/* A window only hears of a provider that comes or goes once it has a style
 * context, and one without a title bar of its own may not have one yet: the
 * sheet goes in while the first window is being realized. */
static void
restyle_windows (GdkDisplay *display)
{
  GListModel *windows = gtk_window_get_toplevels ();
  guint i;

  for (i = 0; i < g_list_model_get_n_items (windows); i++)
    {
      GtkWindow *window = g_list_model_get_item (windows, i);

      if (gtk_widget_get_display (GTK_WIDGET (window)) == display)
        gtk_css_node_invalidate_style_provider (gtk_widget_get_css_node (GTK_WIDGET (window)));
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

/* The hue of the shared clock at @t, for a part that turns at @rate. */
static double
hue_at (Accent *self,
        gint64  t,
        double  rate,
        double  offset)
{
  struct am_look look = { 0 };
  char *direction, *anchor_boot;
  gint64 t0, g0;
  double hue;

  direction = g_settings_get_string (self->look, "direction");
  g_settings_get (self->look, "clock-anchor", "(sxx)", &anchor_boot, &t0, &g0);

  look.turn_seconds = g_settings_get_uint (self->look, "turn-seconds");
  look.backward = g_str_equal (direction, "backward");
  look.anchor.boot = anchor_boot;
  look.anchor.t0 = t0;
  look.anchor.g0 = g0;
  look.rate = am_look_milli (rate, 0, 40);
  look.start = am_look_milli (g_settings_get_double (self->look, "start-hue"), 0, 360);
  look.offset = am_look_milli (offset, -360, 360);

  hue = am_look_hue (&look, t, boot_id ()) / 1000.0;

  g_free (direction);
  g_free (anchor_boot);

  return hue;
}

static guint32
colour_at (Accent *self, gint64 t)
{
  double hue, lightness, chroma;

  hue = hue_at (self, t,
                g_settings_get_double (self->part, "rate"),
                g_settings_get_double (self->part, "hue-offset"));
  lightness = am_look_scaled (g_settings_get_double (self->look, "accent-lightness"),
                              g_settings_get_double (self->look, "lightness-scale"),
                              g_settings_get_double (self->part, "lightness-scale"),
                              0.40, 0.55);
  chroma = am_look_scaled (g_settings_get_double (self->look, "accent-chroma"),
                           g_settings_get_double (self->look, "chroma-scale"),
                           g_settings_get_double (self->part, "chroma-scale"),
                           0.04, 0.15);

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
take_haze_away (Accent *self)
{
  if (self->values == NULL)
    return;

  gtk_style_context_remove_provider_for_display (self->display,
                                                 GTK_STYLE_PROVIDER (self->values));
  gtk_style_context_remove_provider_for_display (self->display,
                                                 GTK_STYLE_PROVIDER (self->sheet));
  g_clear_object (&self->values);
  g_clear_pointer (&self->values_css, g_free);
  restyle_windows (self->display);
  debug ("the haze is gone");
}

/* The shell draws the ground under every see-through window while this file is
 * there, and the window then has none of its own. It is looked at on the step
 * that sets the hue: nothing watches it. */
static gboolean
grounds_are_served (void)
{
  const char *runtime = g_getenv ("XDG_RUNTIME_DIR");
  char *path;
  gboolean served;

  /* not g_get_user_runtime_dir(), which makes up a folder when there is none */
  if (runtime == NULL || *runtime == '\0')
    return FALSE;

  path = g_build_filename (runtime, "arf", "grounds", NULL);
  served = g_file_test (path, G_FILE_TEST_EXISTS);
  g_free (path);

  return served;
}

/* The numbers of the haze that can change. The sheet computes every colour from
 * them; the named colours are for programs whose own style uses them. */
static char *
haze_values (Accent *self,
             gint64  t)
{
  char h[G_ASCII_DTOSTR_BUF_SIZE], c[G_ASCII_DTOSTR_BUF_SIZE], glass[G_ASCII_DTOSTR_BUF_SIZE];
  char *words, *face, *motion, *css;
  const char *family;
  double hue, chroma;
  guint32 accent, ground;

  hue = hue_at (self, t, 1.0, 0);
  chroma = HAZE_CHROMA_BASE * g_settings_get_double (self->look, "chroma-scale");
  accent = am_look_rgb (AM_ACCENT_LIGHTNESS, chroma, hue);
  ground = am_look_rgb (0.25, chroma * 0.55, hue);

  g_ascii_formatd (h, sizeof h, "%.3f", hue);
  g_ascii_formatd (c, sizeof c, "%.4f", chroma);
  g_ascii_formatd (glass, sizeof glass, "%.3f",
                   1.0 - HAZE_GLASS_SLOPE * CLAMP (g_settings_get_double (self->look, "see-through"), 0.0, 1.0));

  words = g_settings_get_string (self->look, "switch-words");
  face = g_settings_get_string (self->look, "label-face");
  motion = g_settings_get_string (self->look, "motion");
  family = g_str_equal (face, "sans") ? "Arf Label Sans" : "Arf Label Mono";

  css = g_strdup_printf (
      "@define-color accent_bg_color #%06x;\n"
      "@define-color accent_fg_color #%06x;\n"
      "@define-color accent_color #%06x;\n"
      ":root {\n"
      "  --arf-h: %s;\n"
      "  --arf-c: %s;\n"
      "  --arf-glass: %s;\n"
      "  --arf-K: %upx;\n"
      "  --arf-label-face: '%s';\n"
      "  --arf-switch-words: %s;\n"
      "  --arf-motion: %s;\n"
      "  --arf-own-ground: %d;\n"
      "}\n",
      accent, ground, accent,
      h, c, glass,
      MIN (g_settings_get_uint (self->look, "corner-size"), 24),
      family,
      g_str_equal (words, "1-0") ? "1-0" : "on-off",
      g_str_equal (motion, "still") ? "still" : g_str_equal (motion, "gentle") ? "gentle" : "full",
      grounds_are_served () ? 0 : 1);

  g_free (words);
  g_free (face);
  g_free (motion);

  return css;
}

static void
paint_haze (Accent *self, gint64 t)
{
  char *css = haze_values (self, t);

  if (g_strcmp0 (css, self->values_css) == 0)
    {
      g_free (css);
      return;
    }

  g_free (self->values_css);
  self->values_css = css;

  validate_windows (self->display);
  absorbing = TRUE;

  if (self->values == NULL)
    {
      self->values = gtk_css_provider_new ();
      gtk_css_provider_load_from_string (self->values, css);
      /* the values after the sheet: at one priority the later one wins */
      gtk_style_context_add_provider_for_display (self->display,
                                                  GTK_STYLE_PROVIDER (self->sheet),
                                                  GTK_STYLE_PROVIDER_PRIORITY_SETTINGS);
      gtk_style_context_add_provider_for_display (self->display,
                                                  GTK_STYLE_PROVIDER (self->values),
                                                  GTK_STYLE_PROVIDER_PRIORITY_SETTINGS);
      restyle_windows (self->display);
    }
  else
    gtk_css_provider_load_from_string (self->values, css);

  validate_windows (self->display);
  absorbing = FALSE;

  debug ("haze for %" G_GINT64_FORMAT, t);
}

static void
on_sheet_error (GtkCssProvider *provider,
                GtkCssSection  *section,
                const GError   *error,
                gboolean       *broken)
{
  if (error->domain != GTK_CSS_PARSER_WARNING)
    *broken = TRUE;
}

/* Reads the sheet, once. One that is empty or has an error in it is no sheet: the
 * numbers alone would recolour a program's accent and nothing else. */
static gboolean
load_sheet (Accent *self)
{
  gboolean broken = FALSE;
  char *rules;

  if (self->sheet != NULL)
    return TRUE;

  self->sheet = gtk_css_provider_new ();
  g_signal_connect (self->sheet, "parsing-error", G_CALLBACK (on_sheet_error), &broken);
  gtk_css_provider_load_from_path (self->sheet, haze_sheet);
  g_signal_handlers_disconnect_by_func (self->sheet, on_sheet_error, &broken);

  rules = gtk_css_provider_to_string (self->sheet);
  broken = broken || *rules == '\0';
  g_free (rules);

  if (broken)
    {
      debug ("no haze: %s is empty or has an error", haze_sheet);
      g_clear_object (&self->sheet);
      g_clear_pointer (&haze_sheet, g_free);
    }

  return !broken;
}

/* The person's own word about how programs look, which the haze does not argue with */
static gboolean
person_overrules_haze (Accent *self)
{
  const char *env = g_getenv ("GTK_THEME");
  GtkInterfaceContrast contrast;
  char *theme;
  gboolean overrules;

  if (env != NULL && *env != '\0')
    return TRUE;

  g_object_get (gtk_settings_get_for_display (self->display),
                "gtk-interface-contrast", &contrast,
                "gtk-theme-name", &theme,
                NULL);
  overrules = contrast == GTK_INTERFACE_CONTRAST_MORE ||
              (theme != NULL && strstr (theme, "HighContrast") != NULL);
  g_free (theme);

  return overrules;
}

static gboolean
haze_wanted (Accent *self)
{
  char *style;
  gboolean wanted;

  if (haze_sheet == NULL)
    return FALSE;

  style = g_settings_get_string (self->look, "style");
  wanted = g_str_equal (style, "haze");
  g_free (style);

  return wanted && !person_overrules_haze (self) && load_sheet (self);
}

static gboolean
accent_wanted (Accent *self)
{
  char *mode;
  gboolean wanted;

  if (!accent_usable)
    return FALSE;

  mode = g_settings_get_string (self->look, "accent-mode");
  wanted = g_str_equal (mode, "look");
  g_free (mode);

  return wanted;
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

  /* by function: the theme and the contrast are listened to for good */
  g_signal_handlers_disconnect_by_func (self->gtk_settings, on_state_changed, self);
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

/* Says what there should be now: the haze, a colour or neither, a timer or none. */
static void
accent_update (Accent *self)
{
  char *battery;
  gboolean haze, colour, still, painted;
  gint64 now, start;
  guint step;

  g_clear_handle_id (&self->timer, g_source_remove);

  haze = haze_wanted (self);
  colour = !haze && accent_wanted (self);
  if (!haze)
    take_haze_away (self);
  if (!colour)
    take_colour_away (self);
  if (!haze && !colour)
    {
      unwatch (self);
      return;
    }

  now = g_get_monotonic_time ();

  if (!has_window_to_paint (self->display))
    {
      /* the sheet goes in before the first window takes its size */
      if (haze && self->values == NULL)
        paint_haze (self, now);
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
          (colour && g_settings_get_double (self->part, "rate") == 0);
  if (haze)
    {
      char *motion = g_settings_get_string (self->look, "motion");

      still = still || g_str_equal (motion, "still");
      g_free (motion);
    }
  step = CLAMP (g_settings_get_uint (self->look, "accent-step-ms"), STEP_MIN_MS, STEP_MAX_MS);
  if (self->on_battery && g_str_equal (battery, "slow"))
    step = MAX (step, BATTERY_STEP_MS);
  g_free (battery);

  painted = haze ? self->values != NULL : self->provider != NULL;
  start = am_look_step_start (now, step);

  if (still)
    {
      /* taken once, then held */
      if (!self->held || !painted)
        {
          self->held_at = now;
          (haze ? paint_haze : paint) (self, now);
        }
      else if (haze)
        {
          /* the hue of then; a ground may have come or gone since */
          paint_haze (self, self->held_at);
        }
      self->held = TRUE;
      debug ("no timer: the colour stands");
      return;
    }

  self->held = FALSE;
  (haze ? paint_haze : paint) (self, start);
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
  g_signal_handlers_disconnect_by_data (gtk_settings_get_for_display (self->display), self);
  if (self->part != NULL)
    g_signal_handlers_disconnect_by_data (self->part, self);
  g_clear_object (&self->look);
  g_clear_object (&self->part);
  g_clear_object (&self->provider);
  g_clear_object (&self->sheet);
  g_clear_object (&self->values);
  g_free (self->values_css);
  g_free (self);
}

/* Looks once, at the program's first window, for what there is to work with. */
static gboolean
find_usable (void)
{
  const char *sheet = g_getenv ("ARF_ARCH_HAZE_CSS");

  accent_usable = g_strcmp0 (g_getenv ("ARF_ARCH_NO_ACCENT"), "1") != 0 &&
                  accent_schema_is_there ();

  if (sheet == NULL || *sheet == '\0')
    sheet = AM_HAZE_SHEET;
  if (g_strcmp0 (g_getenv ("ARF_ARCH_NO_HAZE"), "1") != 0 &&
      g_file_test (sheet, G_FILE_TEST_IS_REGULAR) &&
      haze_schema_is_there ())
    haze_sheet = g_strdup (sheet);

  return accent_usable || haze_sheet != NULL;
}

static int usable = -1;

static void
look_around (void)
{
  if (usable < 0)
    usable = find_usable ();
}

gboolean
gtk_arf_arch_haze_possible (void)
{
  look_around ();

  return haze_sheet != NULL;
}

/* Whether the custom property @name is @word on @widget. This is how a sheet asks
 * a widget to draw itself the haze's way: without one that says so, nothing does.
 * Nothing is copied: every widget is asked when its style changes. */
gboolean
gtk_arf_arch_style_property_is (GtkWidget  *widget,
                                const char *name,
                                const char *word)
{
  GtkCssStyle *style;
  GtkCssVariableValue *value;
  const char *text;
  gsize length;
  int id;

  if (!gtk_arf_arch_haze_possible ())
    return FALSE;

  id = gtk_css_custom_property_pool_lookup (gtk_css_custom_property_pool_get (), name);
  if (id <= 0)
    return FALSE;

  style = gtk_css_node_get_style (gtk_widget_get_css_node (widget));
  value = gtk_css_style_get_custom_property (style, id);
  if (value == NULL)
    return FALSE;

  text = (const char *) g_bytes_get_data (value->bytes, NULL) + value->offset;
  length = value->end_offset - value->offset;
  while (length > 0 && g_ascii_isspace (*text))
    text++, length--;
  while (length > 0 && g_ascii_isspace (text[length - 1]))
    length--;

  return length == strlen (word) && memcmp (text, word, length) == 0;
}

void
gtk_arf_arch_accent_window_changed (GtkWidget *window)
{
  static GQuark quark;
  GdkDisplay *display;
  Accent *self;

  look_around ();
  if (quark == 0)
    quark = g_quark_from_static_string ("gtk-arf-arch-accent");
  if (!usable)
    return;

  display = gtk_widget_get_display (window);
  self = g_object_get_qdata (G_OBJECT (display), quark);
  if (self == NULL)
    {
      if (!gtk_widget_get_mapped (window) && haze_sheet == NULL)
        return;

      self = g_new0 (Accent, 1);
      self->display = display;
      self->look = g_settings_new (SCHEMA);
      g_signal_connect_swapped (self->look, "changed", G_CALLBACK (on_look_changed), self);
      if (accent_usable)
        {
          self->part = g_settings_new (SCHEMA ".accent");
          g_signal_connect_swapped (self->part, "changed", G_CALLBACK (on_look_changed), self);
        }
      if (haze_sheet != NULL)
        {
          GtkSettings *settings = gtk_settings_get_for_display (display);

          g_signal_connect_swapped (settings, "notify::gtk-theme-name",
                                    G_CALLBACK (on_look_changed), self);
          g_signal_connect_swapped (settings, "notify::gtk-interface-contrast",
                                    G_CALLBACK (on_look_changed), self);
        }
      g_object_set_qdata_full (G_OBJECT (display), quark, self, accent_free);
    }

  accent_update (self);
}
