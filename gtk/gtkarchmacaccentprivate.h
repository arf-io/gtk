#pragma once

#include "gtkwidget.h"

G_BEGIN_DECLS

void gtk_arch_mac_accent_window_changed (GtkWidget *window);

/* TRUE while a step of the highlight is being applied: a style computed now keeps
 * the transitions that run and starts none. */
gboolean gtk_arch_mac_accent_absorbing (void);

G_END_DECLS
