/* arch-mac: a label in the gap of an outline.
 *
 * A widget with the custom property --arf-legend: 1 that lies over the top line
 * of a widget with --arf-fieldset: 1 in the same window leaves a gap there, of
 * its width and 7px to each side; a GtkLabel counts by its words, which can be
 * less than it is given. Only the border is cut; the background stays.
 * Custom properties are inherited, so the sheet gives every widget 0 for both
 * with its universal selector, and a widget is marked where a rule says 1: a
 * frame inside a frame is a fieldset like the one around it.
 *
 * Without the properties, and in every program without the haze style sheet,
 * nothing is kept and borders are drawn as ever.
 */

#include "config.h"

#include "gtkarchmacoutlineprivate.h"

#include "gtkarchmacaccentprivate.h"
#include "gtkcssboxesimplprivate.h"
#include "gtklabel.h"
#include "gtksnapshot.h"
#include "gtkwidgetprivate.h"
#include "gtkrenderborderprivate.h"

#define GAP 7

static GHashTable *legends;
static GHashTable *fieldsets;

static void
redraw_fieldsets (GtkWidget *legend)
{
  GHashTableIter iter;
  gpointer fieldset;

  if (fieldsets == NULL)
    return;

  g_hash_table_iter_init (&iter, fieldsets);
  while (g_hash_table_iter_next (&iter, &fieldset, NULL))
    if (legend == NULL || gtk_widget_get_root (fieldset) == gtk_widget_get_root (legend))
      gtk_widget_queue_draw (fieldset);
}

static void
widget_gone (gpointer  set,
             GObject  *widget)
{
  g_hash_table_remove (set, widget);
  if (set == legends)
    redraw_fieldsets (NULL);
}

/* TRUE if @widget joined or left @set */
static gboolean
keep (GHashTable **set,
      GtkWidget   *widget,
      gboolean     wanted)
{
  gboolean kept = *set != NULL && g_hash_table_contains (*set, widget);

  if (kept == wanted)
    return FALSE;

  if (*set == NULL)
    *set = g_hash_table_new (NULL, NULL);

  if (wanted)
    {
      g_hash_table_add (*set, widget);
      g_object_weak_ref (G_OBJECT (widget), widget_gone, *set);
    }
  else
    {
      g_hash_table_remove (*set, widget);
      g_object_weak_unref (G_OBJECT (widget), widget_gone, *set);
    }

  return TRUE;
}

void
gtk_arch_mac_outline_css_changed (GtkWidget *widget)
{
  if (!gtk_arch_mac_haze_possible ())
    return;

  if (keep (&legends, widget, gtk_arch_mac_style_property_is (widget, "--arf-legend", "1")))
    {
      GtkWidget *parent = gtk_widget_get_parent (widget);

      /* a frame measures and places a legend otherwise than a label above it */
      if (parent != NULL)
        gtk_widget_queue_resize (parent);
      redraw_fieldsets (NULL);
    }
  if (keep (&fieldsets, widget, gtk_arch_mac_style_property_is (widget, "--arf-fieldset", "1")))
    gtk_widget_queue_draw (widget);
}

gboolean
gtk_arch_mac_outline_is_legend (GtkWidget *widget)
{
  return legends != NULL && g_hash_table_contains (legends, widget);
}

void
gtk_arch_mac_outline_moved (GtkWidget *widget)
{
  if (gtk_arch_mac_outline_is_legend (widget))
    redraw_fieldsets (widget);
}

/* A label can be given a whole line, as libadwaita gives the title of a group:
 * narrows @r, which is in @fieldset's coordinates, to the words. */
static void
narrow_to_words (GtkWidget       *legend,
                 GtkWidget       *fieldset,
                 graphene_rect_t *r)
{
  PangoRectangle words;
  graphene_point_t from;
  int x, y;

  if (!GTK_IS_LABEL (legend))
    return;

  pango_layout_get_pixel_extents (gtk_label_get_layout (GTK_LABEL (legend)), NULL, &words);
  gtk_label_get_layout_offsets (GTK_LABEL (legend), &x, &y);

  if (words.width < r->size.width &&
      gtk_widget_compute_point (legend, fieldset,
                                &GRAPHENE_POINT_INIT (x + words.x, y + words.y), &from))
    {
      r->origin.x = from.x;
      r->size.width = words.width;
    }
}

/* The first legend over the top line of @fieldset, as far as it reaches along it */
static gboolean
find_gap (GtkWidget             *fieldset,
          const graphene_rect_t *box,
          float                 *from,
          float                 *to)
{
  GHashTableIter iter;
  gpointer legend;

  if (legends == NULL)
    return FALSE;

  g_hash_table_iter_init (&iter, legends);
  while (g_hash_table_iter_next (&iter, &legend, NULL))
    {
      graphene_rect_t r;

      if (gtk_widget_get_root (legend) != gtk_widget_get_root (fieldset) ||
          !gtk_widget_get_mapped (legend) ||
          !gtk_widget_compute_bounds (legend, fieldset, &r) ||
          r.size.width <= 0 ||
          r.origin.y > box->origin.y + 1 ||
          r.origin.y + r.size.height <= box->origin.y)
        continue;

      narrow_to_words (legend, fieldset, &r);
      *from = MAX (r.origin.x - GAP, box->origin.x);
      *to = MIN (r.origin.x + r.size.width + GAP, box->origin.x + box->size.width);
      if (*to > *from)
        return TRUE;
    }

  return FALSE;
}

static void
draw_part (GtkCssBoxes *boxes,
           GtkSnapshot *snapshot,
           float        x,
           float        y,
           float        width,
           float        height)
{
  if (width <= 0 || height <= 0)
    return;

  gtk_snapshot_push_clip (snapshot, &GRAPHENE_RECT_INIT (x, y, width, height));
  gtk_css_style_snapshot_border (boxes, snapshot);
  gtk_snapshot_pop (snapshot);
}

void
gtk_arch_mac_outline_snapshot_border (GtkWidget   *widget,
                                      GtkCssBoxes *boxes,
                                      GtkSnapshot *snapshot)
{
  const graphene_rect_t *box;
  float from, to, right, half;

  if (fieldsets == NULL || !g_hash_table_contains (fieldsets, widget))
    {
      gtk_css_style_snapshot_border (boxes, snapshot);
      return;
    }

  box = &gtk_css_boxes_get_border_box (boxes)->bounds;
  if (!find_gap (widget, box, &from, &to))
    {
      gtk_css_style_snapshot_border (boxes, snapshot);
      return;
    }

  right = box->origin.x + box->size.width;
  half = box->size.height / 2;
  draw_part (boxes, snapshot, box->origin.x, box->origin.y, from - box->origin.x, box->size.height);
  draw_part (boxes, snapshot, to, box->origin.y, right - to, box->size.height);
  draw_part (boxes, snapshot, from, box->origin.y + half, to - from, box->size.height - half);
}
