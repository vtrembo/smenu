#ifndef SMENU_WAYLAND_H
#define SMENU_WAYLAND_H

struct smenu_state;

void wayland_init(struct smenu_state *state);
void wayland_create_surface(struct smenu_state *state);
void wayland_destroy(struct smenu_state *state);

#endif
