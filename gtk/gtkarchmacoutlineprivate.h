#pragma once

#include "gtkcssboxesprivate.h"
#include "gtkwidget.h"

G_BEGIN_DECLS

void     gtk_arch_mac_outline_css_changed     (GtkWidget   *widget);

/* @widget was given its place or lost it */
void     gtk_arch_mac_outline_moved           (GtkWidget   *widget);

gboolean gtk_arch_mac_outline_is_legend       (GtkWidget   *widget);

/* The border of @widget, open where a legend lies over its top line */
void     gtk_arch_mac_outline_snapshot_border (GtkWidget   *widget,
                                               GtkCssBoxes *boxes,
                                               GtkSnapshot *snapshot);

G_END_DECLS
