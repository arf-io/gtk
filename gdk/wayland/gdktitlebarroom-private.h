#pragma once

#include "gdktoplevel.h"

/* The room the shell's shared row takes at the ends of a window's top bar
 * (arf_titlebar_v1). Private: nothing here is exported.
 */

typedef enum {
  GDK_TITLEBAR_PART_NONE,
  GDK_TITLEBAR_PART_START,
  GDK_TITLEBAR_PART_SIDEBAR,
  GDK_TITLEBAR_PART_END
} GdkTitlebarPart;

/* A widget that can keep room says where it is, or NONE when it is gone. */
void     gdk_wayland_toplevel_set_titlebar_part (GdkToplevel     *toplevel,
                                                 gpointer         widget,
                                                 GdkTitlebarPart  part);

/* TRUE if room was asked for. @kept: there is a part at both ends, so the
 * room is to be kept. "titlebar-room-changed" tells of any change.
 */
gboolean gdk_wayland_toplevel_get_titlebar_room (GdkToplevel *toplevel,
                                                 guint       *left,
                                                 guint       *right,
                                                 guint       *height,
                                                 gboolean    *kept);
