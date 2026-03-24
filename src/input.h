#ifndef SMENU_INPUT_H
#define SMENU_INPUT_H

#include <stdint.h>

struct smenu_state;

void input_handle_keymap(struct smenu_state *state, uint32_t format,
                         int32_t fd, uint32_t size);
void input_handle_key(struct smenu_state *state, uint32_t key,
                      uint32_t key_state);
void input_handle_modifiers(struct smenu_state *state,
                            uint32_t mods_depressed, uint32_t mods_latched,
                            uint32_t mods_locked, uint32_t group);
void input_handle_repeat(struct smenu_state *state);

#endif
