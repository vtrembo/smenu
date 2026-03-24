#ifndef SMENU_DESKTOP_H
#define SMENU_DESKTOP_H

struct smenu_item;

/* Scan XDG application directories for .desktop files.
 * Allocates and fills *items_out. Returns item count. */
int desktop_scan(struct smenu_item **items_out);

#endif
