#ifndef SMENU_FUZZY_H
#define SMENU_FUZZY_H

#include <stdbool.h>

struct smenu_state;

int fuzzy_match(const char *query, int query_len, const char *item,
                int *positions, int max_positions, bool insensitive);
void fuzzy_update_matches(struct smenu_state *state);

#endif
