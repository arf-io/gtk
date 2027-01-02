#pragma once

#include "gtkwidget.h"

G_BEGIN_DECLS

/* Puts the classes of the value on the filled part of @bar again. */
typedef void (*GtkArfArchValueApply) (GtkWidget *bar);

void gtk_arf_arch_value_css_changed (GtkWidget            *bar,
                                     GtkArfArchValueApply  apply);

/* Whether the sheet ever asked about @bar. Where it did not there is nothing to
 * put on it or take off it. */
gboolean gtk_arf_arch_value_concerns (GtkWidget *bar);

/* Which of the fourteen classes @bar shows now, on its way to the one for
 * @fraction of the way from its least to its most; -1 for none: the sheet does
 * not ask for them, or there is no value (@fraction below 0). */
int  gtk_arf_arch_value_step        (GtkWidget *bar,
                                     double     fraction);

void gtk_arf_arch_value_set_class   (GtkWidget *filled,
                                     int        step);

G_END_DECLS
