#pragma once

#include "gtkcssboxesprivate.h"
#include "gtkwidget.h"

G_BEGIN_DECLS

void     gtk_arf_arch_outline_css_changed     (GtkWidget   *widget);

/* @widget was given its place or lost it */
void     gtk_arf_arch_outline_moved           (GtkWidget   *widget);

gboolean gtk_arf_arch_outline_is_legend       (GtkWidget   *widget);

/* The border of @widget, open where a legend lies over its top line */
void     gtk_arf_arch_outline_snapshot_border (GtkWidget   *widget,
                                               GtkCssBoxes *boxes,
                                               GtkSnapshot *snapshot);

G_END_DECLS
