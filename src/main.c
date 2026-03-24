#include "smenu.h"
#include "config.h"
#include "desktop.h"
#include "fuzzy.h"
#include "icons.h"
#include "input.h"
#include "render.h"
#include "wayland.h"

#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define SMENU_VERSION "0.1.0"

static void print_usage(void)
{
    fprintf(stderr,
        "Usage: smenu [OPTIONS]\n"
        "\n"
        "Options:\n"
        "  --at-cursor      Open near mouse pointer\n"
        "  --center         Open centered on active monitor (default)\n"
        "  --launcher       Application launcher mode (reads .desktop files)\n"
        "  --prompt TEXT     Set prompt string\n"
        "  --font NAME      Font family (default: \"JetBrains Mono\")\n"
        "  --font-size N    Font size in points (default: 13)\n"
        "  --width N        Menu width in pixels (default: 600)\n"
        "  --max-visible N  Max visible items (default: 15)\n"
        "  --height N       Menu height in pixels (0 = dynamic)\n"
        "  --timing         Print first-frame timing to stderr\n"
        "  -h, --help       Show help\n"
        "  -v, --version    Show version\n"
        "\n"
        "Input: pipe lines via stdin\n"
        "Output: selected line to stdout\n");
}

static void parse_args(struct smenu_state *state, int argc, char **argv)
{
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--at-cursor") == 0) {
            state->config.position = SMENU_POS_CURSOR;
        } else if (strcmp(argv[i], "--center") == 0) {
            state->config.position = SMENU_POS_CENTER;
        } else if (strcmp(argv[i], "--prompt") == 0 && i + 1 < argc) {
            snprintf(state->config.prompt, sizeof(state->config.prompt),
                     "%s", argv[++i]);
        } else if (strcmp(argv[i], "--font") == 0 && i + 1 < argc) {
            snprintf(state->config.font_name, sizeof(state->config.font_name),
                     "%s", argv[++i]);
        } else if (strcmp(argv[i], "--font-size") == 0 && i + 1 < argc) {
            state->config.font_size = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--width") == 0 && i + 1 < argc) {
            state->config.width = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--max-visible") == 0 && i + 1 < argc) {
            state->config.max_visible = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--height") == 0 && i + 1 < argc) {
            state->config.height = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--launcher") == 0) {
            state->launcher = true;
        } else if (strcmp(argv[i], "--timing") == 0) {
            state->timing = true;
        } else if (strcmp(argv[i], "-h") == 0 ||
                   strcmp(argv[i], "--help") == 0) {
            print_usage();
            exit(0);
        } else if (strcmp(argv[i], "-v") == 0 ||
                   strcmp(argv[i], "--version") == 0) {
            printf("smenu %s\n", SMENU_VERSION);
            exit(0);
        }
    }
}

static void read_stdin_items(struct smenu_state *state)
{
    if (isatty(STDIN_FILENO)) {
        fprintf(stderr, "smenu: no input (stdin is a terminal)\n");
        exit(1);
    }

    size_t capacity = 256;
    state->items = malloc(capacity * sizeof(struct smenu_item));
    state->item_count = 0;

    char *line = NULL;
    size_t line_cap = 0;
    ssize_t len = 0;

    while ((len = getline(&line, &line_cap, stdin)) > 0) {
        if (line[len - 1] == '\n') {
            line[--len] = '\0';
        }
        if (len == 0) {
            continue;
        }

        if ((size_t)state->item_count >= capacity) {
            capacity *= 2;
            struct smenu_item *tmp = realloc(state->items,
                                             capacity * sizeof(struct smenu_item));
            if (!tmp) {
                break;
            }
            state->items = tmp;
        }
        state->items[state->item_count] = (struct smenu_item){
            .text = strdup(line),
            .output = NULL,
            .icon_name = NULL,
            .icon_path = NULL,
        };
        state->item_count++;
    }
    free(line);

    if (state->item_count > 0) {
        state->matches = malloc((size_t)state->item_count *
                                sizeof(struct smenu_match));
    }
}

static uint64_t get_time_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000 + (uint64_t)ts.tv_nsec / 1000000;
}

int main(int argc, char *argv[])
{
    struct timespec t_start;
    clock_gettime(CLOCK_MONOTONIC, &t_start);

    struct smenu_state state = {0};

    /* 1. Defaults */
    config_defaults(&state.config);

    /* 2. Load user config */
    char *config_path = config_find_path();
    if (config_path) {
        config_load(&state.config, config_path);
        free(config_path);
    }

    /* 3. CLI overrides */
    parse_args(&state, argc, argv);

    /* 4. Read items */
    if (state.launcher) {
        if (state.config.height == 0) {
            state.config.height = 400;
        }
        state.item_count = desktop_scan(&state.items);
        if (state.item_count > 0) {
            state.matches = malloc((size_t)state.item_count *
                                   sizeof(struct smenu_match));
            icon_resolve_all(state.items, state.item_count);
            icon_cache_init(&state.icon_cache, state.item_count, 24, 256);
        }
    } else {
        read_stdin_items(&state);
    }

    /* 5. Create font description */
    state.font_desc = pango_font_description_new();
    pango_font_description_set_family(state.font_desc,
                                       state.config.font_name);
    pango_font_description_set_size(state.font_desc,
                                     state.config.font_size * PANGO_SCALE);

    /* 6. Initialize matches (all items visible initially) */
    fuzzy_update_matches(&state);

    /* 7. Initialize Wayland */
    state.input.xkb_ctx = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
    wayland_init(&state);
    wayland_create_surface(&state);

    /* 8. Event loop */
    state.running = true;
    int wl_fd = wl_display_get_fd(state.wl.display);
    bool first_frame = state.timing;

    while (state.running) {
        /* Flush and prepare */
        while (wl_display_prepare_read(state.wl.display) != 0) {
            wl_display_dispatch_pending(state.wl.display);
        }
        wl_display_flush(state.wl.display);

        struct pollfd fds[1] = {{.fd = wl_fd, .events = POLLIN}};

        int timeout_ms = state.needs_render ? 0 : -1;
        if (state.input.repeat_key != 0) {
            uint64_t now = get_time_ms();
            int64_t delta = (int64_t)state.input.repeat_next - (int64_t)now;
            timeout_ms = delta > 0 ? (int)delta : 0;
        }

        int ret = poll(fds, 1, timeout_ms);

        if (ret > 0 && (fds[0].revents & POLLIN)) {
            wl_display_read_events(state.wl.display);
        } else {
            wl_display_cancel_read(state.wl.display);
        }

        wl_display_dispatch_pending(state.wl.display);

        /* Handle key repeat */
        input_handle_repeat(&state);

        /* Render if needed */
        if (state.needs_render) {
            render_frame(&state);
            if (first_frame && !state.needs_render) {
                struct timespec t_now;
                clock_gettime(CLOCK_MONOTONIC, &t_now);
                double elapsed = (double)(t_now.tv_sec - t_start.tv_sec) * 1000.0 +
                                 (double)(t_now.tv_nsec - t_start.tv_nsec) / 1e6;
                fprintf(stderr, "smenu: first frame in %.1f ms\n", elapsed);
                first_frame = false;
            }
        }

        if (wl_display_get_error(state.wl.display)) {
            break;
        }
    }

    /* 9. Output result */
    if (!state.cancelled && state.match_count > 0) {
        int idx = state.matches[state.selected].item_index;
        const char *out = state.items[idx].output
                          ? state.items[idx].output
                          : state.items[idx].text;
        printf("%s\n", out);
    }

    /* 10. Cleanup */
    wayland_destroy(&state);

    if (state.input.xkb_state) {
        xkb_state_unref(state.input.xkb_state);
    }
    if (state.input.xkb_keymap) {
        xkb_keymap_unref(state.input.xkb_keymap);
    }
    xkb_context_unref(state.input.xkb_ctx);

    if (state.font_desc) {
        pango_font_description_free(state.font_desc);
    }

    if (state.launcher) {
        icon_cache_destroy(&state.icon_cache);
    }

    for (int i = 0; i < state.item_count; i++) {
        free(state.items[i].text);
        free(state.items[i].output);
        free(state.items[i].icon_name);
        free(state.items[i].icon_path);
    }
    free(state.items);
    free(state.matches);

    return state.cancelled ? 1 : 0;
}
