#pragma once

#include "gtkwidget.h"

/* Let the only tab of a tab bar that is the window's title row move the window.
 * @handle is a GtkWindowHandle. Private: nothing here is exported.
 */
void gtk_arch_mac_title_tabs_attach (GtkWidget *handle);
