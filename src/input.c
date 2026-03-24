#include "input.h"
#include "smenu.h"
#include "unicode.h"
#include "fuzzy.h"
#include "render.h"

#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#include <xkbcommon/xkbcommon.h>

static uint64_t get_time_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000 + (uint64_t)ts.tv_nsec / 1000000;
}

void input_handle_keymap(struct smenu_state *state, uint32_t format,
                         int32_t fd, uint32_t size)
{
    if (format != WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1) {
        close(fd);
        return;
    }

    char *map_str = mmap(NULL, size, PROT_READ, MAP_PRIVATE, fd, 0);
    if (map_str == MAP_FAILED) {
        close(fd);
        return;
    }

    if (state->input.xkb_keymap) {
        xkb_keymap_unref(state->input.xkb_keymap);
    }
    if (state->input.xkb_state) {
        xkb_state_unref(state->input.xkb_state);
    }

    state->input.xkb_keymap = xkb_keymap_new_from_string(
        state->input.xkb_ctx, map_str,
        XKB_KEYMAP_FORMAT_TEXT_V1, XKB_KEYMAP_COMPILE_NO_FLAGS);

    munmap(map_str, size);
    close(fd);

    if (state->input.xkb_keymap) {
        state->input.xkb_state = xkb_state_new(state->input.xkb_keymap);
    }
}

void input_handle_modifiers(struct smenu_state *state,
                            uint32_t mods_depressed, uint32_t mods_latched,
                            uint32_t mods_locked, uint32_t group)
{
    if (state->input.xkb_state) {
        xkb_state_update_mask(state->input.xkb_state,
                              mods_depressed, mods_latched, mods_locked,
                              0, 0, group);
    }
}

static void insert_text(struct smenu_state *state, const char *text, int len)
{
    if (state->query_len + len >= (int)sizeof(state->query)) {
        return;
    }

    /* Move text after cursor to make room */
    memmove(&state->query[state->cursor_pos + len],
            &state->query[state->cursor_pos],
            (size_t)(state->query_len - state->cursor_pos));

    memcpy(&state->query[state->cursor_pos], text, (size_t)len);
    state->query_len += len;
    state->cursor_pos += len;
    state->query[state->query_len] = '\0';
}

static void delete_backward(struct smenu_state *state)
{
    if (state->cursor_pos <= 0) {
        return;
    }

    int prev = utf8_prev(state->query, state->cursor_pos);
    int removed = state->cursor_pos - prev;

    memmove(&state->query[prev],
            &state->query[state->cursor_pos],
            (size_t)(state->query_len - state->cursor_pos));

    state->query_len -= removed;
    state->cursor_pos = prev;
    state->query[state->query_len] = '\0';
}

static void clear_query(struct smenu_state *state)
{
    state->query[0] = '\0';
    state->query_len = 0;
    state->cursor_pos = 0;
}

static void process_key(struct smenu_state *state, uint32_t keycode)
{
    if (!state->input.xkb_state) {
        return;
    }

    xkb_keysym_t sym = xkb_state_key_get_one_sym(state->input.xkb_state,
                                                   keycode);

    bool ctrl = xkb_state_mod_name_is_active(
        state->input.xkb_state, XKB_MOD_NAME_CTRL,
        XKB_STATE_MODS_EFFECTIVE);

    bool query_changed = false;

    if (ctrl) {
        switch (sym) {
        case XKB_KEY_a:  /* select all = clear */
        case XKB_KEY_u:  /* clear line */
            clear_query(state);
            query_changed = true;
            break;
        case XKB_KEY_c:
        case XKB_KEY_bracketleft:
            state->cancelled = true;
            state->running = false;
            return;
        case XKB_KEY_s:
        case XKB_KEY_n:
            sym = XKB_KEY_Down;
            break;
        case XKB_KEY_w:
        case XKB_KEY_p:
            sym = XKB_KEY_Up;
            break;
        default:
            break;
        }
    }

    switch (sym) {
    case XKB_KEY_Escape:
        state->cancelled = true;
        state->running = false;
        return;

    case XKB_KEY_Return:
    case XKB_KEY_KP_Enter:
        state->running = false;
        return;

    case XKB_KEY_BackSpace:
        if (!ctrl) {
            delete_backward(state);
            query_changed = true;
        }
        break;

    case XKB_KEY_Up:
        if (state->selected > 0) {
            state->selected--;
            if (state->selected < state->scroll_offset) {
                state->scroll_offset = state->selected;
            }
        }
        state->needs_render = true;
        break;

    case XKB_KEY_Down:
        if (state->selected < state->match_count - 1) {
            state->selected++;
            if (state->selected >= state->scroll_offset + state->config.max_visible) {
                state->scroll_offset = state->selected - state->config.max_visible + 1;
            }
        }
        state->needs_render = true;
        break;

    default:
        if (!ctrl) {
            char buf[8];
            int len = xkb_state_key_get_utf8(state->input.xkb_state,
                                              keycode, buf, sizeof(buf));
            if (len > 0 && (unsigned char)buf[0] >= 0x20) {
                insert_text(state, buf, len);
                query_changed = true;
            }
        }
        break;
    }

    if (query_changed) {
        fuzzy_update_matches(state);
        state->selected = 0;
        state->scroll_offset = 0;
        state->needs_render = true;
    }
}

void input_handle_key(struct smenu_state *state, uint32_t key,
                      uint32_t key_state)
{
    uint32_t keycode = key + 8;

    if (key_state == WL_KEYBOARD_KEY_STATE_PRESSED) {
        process_key(state, keycode);

        if (state->input.repeat_rate > 0) {
            state->input.repeat_key = keycode;
            state->input.repeat_next = get_time_ms() +
                                        (uint64_t)state->input.repeat_delay;
        }
    } else {
        if (keycode == state->input.repeat_key) {
            state->input.repeat_key = 0;
        }
    }
}

void input_handle_repeat(struct smenu_state *state)
{
    if (state->input.repeat_key == 0) {
        return;
    }

    uint64_t now = get_time_ms();
    if (now >= state->input.repeat_next) {
        process_key(state, state->input.repeat_key);
        if (state->input.repeat_rate > 0) {
            state->input.repeat_next = now + 1000 / (uint64_t)state->input.repeat_rate;
        }
    }
}
