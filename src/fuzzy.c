#include "fuzzy.h"
#include "smenu.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

static inline char to_lower(char c)
{
    if (c >= 'A' && c <= 'Z') {
        return (char)(c + ('a' - 'A'));
    }
    return c;
}

static bool is_boundary(char prev_ch, char cur_ch)
{
    if (prev_ch == ' ' || prev_ch == '_' || prev_ch == '-' ||
        prev_ch == '/' || prev_ch == '.') {
        return true;
    }
    /* camelCase boundary */
    if (prev_ch >= 'a' && prev_ch <= 'z' &&
        cur_ch >= 'A' && cur_ch <= 'Z') {
        return true;
    }
    return false;
}

int fuzzy_match(const char *query, int query_len, const char *item,
                int *positions, int max_positions, bool insensitive)
{
    if (query_len == 0) {
        return 0;
    }

    int item_len = (int)strlen(item);
    int qi = 0;
    int score = 0;
    int consecutive = 0;
    int match_count = 0;

    for (int ii = 0; ii < item_len && qi < query_len; ii++) {
        char qc = insensitive ? to_lower(query[qi]) : query[qi];
        char ic = insensitive ? to_lower(item[ii]) : item[ii];

        if (qc == ic) {
            /* Bonus for consecutive matches */
            consecutive++;
            score += consecutive * 2;

            /* Bonus for first character match */
            if (ii == 0) {
                score += 10;
            }

            /* Bonus for word boundary match */
            if (ii > 0 && is_boundary(item[ii - 1], item[ii])) {
                score += 5;
            }

            if (positions && match_count < max_positions) {
                positions[match_count] = ii;
            }
            match_count++;
            qi++;
        } else {
            consecutive = 0;
        }
    }

    /* All query chars must match */
    if (qi < query_len) {
        return -1;
    }

    return score;
}

static int match_compare(const void *a, const void *b)
{
    const struct smenu_match *ma = a;
    const struct smenu_match *mb = b;

    if (mb->score != ma->score) {
        return mb->score - ma->score;
    }
    return ma->item_index - mb->item_index;
}

void fuzzy_update_matches(struct smenu_state *state)
{
    state->match_count = 0;

    for (int i = 0; i < state->item_count; i++) {
        struct smenu_match *m = &state->matches[state->match_count];
        m->item_index = i;
        m->match_count = 0;

        int score = fuzzy_match(state->query, state->query_len,
                                state->items[i].text,
                                m->match_positions, 64,
                                state->config.insensitive);

        if (score >= 0) {
            m->score = score;
            /* Count how many positions were filled */
            m->match_count = state->query_len;
            state->match_count++;
        }
    }

    if (state->query_len > 0 && state->match_count > 1) {
        qsort(state->matches, (size_t)state->match_count,
              sizeof(struct smenu_match), match_compare);
    }
}
