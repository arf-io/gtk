#pragma once

#include "gtkwidget.h"

G_BEGIN_DECLS

void gtk_arch_mac_accent_window_changed (GtkWidget *window);

/* TRUE while a step of the highlight is being applied: a style computed now keeps
 * the transitions that run and starts none. */
gboolean gtk_arch_mac_accent_absorbing (void);

/* TRUE when this program can have the haze sheet at all. */
gboolean gtk_arch_mac_haze_possible (void);

/* Whether a custom property is @word on @widget. Never in a program that cannot
 * have the haze. */
gboolean gtk_arch_mac_style_property_is (GtkWidget  *widget,
                                         const char *name,
                                         const char *word);

G_END_DECLS
