/* arch-mac: a bar's colour is its value.
 *
 * Where the custom property --arf-value-colours is 1 on a GtkScale,
 * GtkProgressBar or GtkLevelBar, its filled part carries one of the style classes
 * .arf-v0 to .arf-v13 for the value: .arf-v0 at the least, .arf-v13 at the most,
 * the other way round on a bar with the class .arf-reversed. The sheet gives each
 * class its colour. A change walks through the classes between, one at a time, at
 * the pace that takes half a second from end to end (slower where frames come
 * slowly: no class is left out for that), so the colour passes through every
 * colour on the way. A new value does not start the pace again, so a bar that is
 * fed faster than that keeps moving towards what it was last told. It jumps when the bar is
 * not on screen, when animations are off and with --arf-motion 'still'. A frame
 * is asked for only while a walk goes on.
 */

#include "config.h"

#include "gtkarchmacvalueprivate.h"

#include "gtkarchmacaccentprivate.h"
#include "gtksettings.h"
#include "gtkwidgetprivate.h"

#include <math.h>

#define STEPS 14
#define WALK_US (500 * G_TIME_SPAN_MILLISECOND)
#define STEP_US (WALK_US / (STEPS - 1))

typedef struct
{
  GtkArchMacValueApply apply;
  gboolean asked;               /* by the sheet */
  gboolean still;
  double fraction;              /* the last one heard of */
  int shown;                    /* -1: none */
  int target;
  gint64 walked;                /* towards the next step, of STEP_US */
  gint64 last;                  /* the walk's last frame; 0 before the first */
  guint tick;
} Value;

static const char *const step_classes[STEPS] = {
  "arf-v0", "arf-v1", "arf-v2", "arf-v3", "arf-v4", "arf-v5", "arf-v6",
  "arf-v7", "arf-v8", "arf-v9", "arf-v10", "arf-v11", "arf-v12", "arf-v13"
};

static GQuark
value_quark (void)
{
  return g_quark_from_static_string ("gtk-arch-mac-value");
}

void
gtk_arch_mac_value_set_class (GtkWidget *filled,
                              int        step)
{
  int i;

  for (i = 0; i < STEPS; i++)
    if (i != step && gtk_widget_has_css_class (filled, step_classes[i]))
      gtk_widget_remove_css_class (filled, step_classes[i]);

  if (step >= 0 && step < STEPS)
    gtk_widget_add_css_class (filled, step_classes[step]);
}

static void
end_walk (GtkWidget *bar,
          Value     *value)
{
  if (value->tick != 0)
    gtk_widget_remove_tick_callback (bar, value->tick);
  value->tick = 0;
}

static gboolean
walk (GtkWidget     *bar,
      GdkFrameClock *clock,
      gpointer       data)
{
  Value *value = data;
  gint64 now;

  now = gdk_frame_clock_get_frame_time (clock);
  /* By frames: a frame counts for no more than one step's time, so a slow one
   * does not make the walk leap. The first only starts it; outside a frame the
   * clock still has the time of the last one, on a window at rest long ago. */
  if (value->last != 0)
    value->walked += MIN (now - value->last, STEP_US);
  value->last = now;

  if (value->walked >= STEP_US && value->shown != value->target)
    {
      value->walked -= STEP_US;
      value->shown += value->target > value->shown ? 1 : -1;
      value->apply (bar);
    }

  if (value->shown != value->target)
    return G_SOURCE_CONTINUE;

  value->tick = 0;
  return G_SOURCE_REMOVE;
}

static void
on_classes_changed (GtkWidget  *bar,
                    GParamSpec *pspec,
                    gpointer    data)
{
  Value *value = data;

  if (value->asked)
    value->apply (bar);
}

static void
value_free (gpointer data)
{
  /* a widget that goes away has dropped its tick callbacks already */
  g_free (data);
}

void
gtk_arch_mac_value_css_changed (GtkWidget            *bar,
                                GtkArchMacValueApply  apply)
{
  Value *value;
  gboolean asked, still;

  if (!gtk_arch_mac_haze_possible ())
    return;

  value = g_object_get_qdata (G_OBJECT (bar), value_quark ());

  asked = gtk_arch_mac_style_property_is (bar, "--arf-value-colours", "1");

  if (value == NULL)
    {
      if (!asked)
        return;

      value = g_new0 (Value, 1);
      value->apply = apply;
      value->shown = -1;
      g_object_set_qdata_full (G_OBJECT (bar), value_quark (), value, value_free);
      /* a bar can be turned round at any time */
      g_signal_connect (bar, "notify::css-classes", G_CALLBACK (on_classes_changed), value);
    }

  still = gtk_arch_mac_style_property_is (bar, "--arf-motion", "still");

  if (asked == value->asked && still == value->still)
    return;

  value->asked = asked;
  value->still = still;
  end_walk (bar, value);
  value->shown = -1;
  apply (bar);
}

gboolean
gtk_arch_mac_value_concerns (GtkWidget *bar)
{
  return g_object_get_qdata (G_OBJECT (bar), value_quark ()) != NULL;
}

int
gtk_arch_mac_value_step (GtkWidget *bar,
                         double     fraction)
{
  Value *value = g_object_get_qdata (G_OBJECT (bar), value_quark ());
  gboolean animations;
  int target;

  if (value == NULL)
    return -1;

  if (!value->asked || fraction < 0 || isnan (fraction))
    {
      end_walk (bar, value);
      value->shown = -1;
      return -1;
    }

  if (gtk_widget_has_css_class (bar, "arf-reversed"))
    fraction = 1.0 - fraction;
  target = (int) lround (CLAMP (fraction, 0.0, 1.0) * (STEPS - 1));

  g_object_get (gtk_widget_get_settings (bar), "gtk-enable-animations", &animations, NULL);

  if (value->shown < 0 ||
      !animations || value->still || !gtk_widget_get_mapped (bar))
    {
      end_walk (bar, value);
      value->shown = target;
      return target;
    }

  value->target = target;
  if (value->tick == 0 && target != value->shown)
    {
      value->last = 0;
      value->tick = gtk_widget_add_tick_callback (bar, walk, value, NULL);
    }

  return value->shown;
}
