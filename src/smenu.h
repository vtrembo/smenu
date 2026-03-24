#ifndef SMENU_SMENU_H
#define SMENU_SMENU_H

#include <stdbool.h>
#include <stdint.h>
#include <pango/pango.h>
#include <wayland-client.h>
#include <xkbcommon/xkbcommon.h>

#include "pool.h"
#include "icons.h"

/* Forward declarations for protocol types */
struct zwlr_layer_shell_v1;
struct zwlr_layer_surface_v1;
struct wp_fractional_scale_manager_v1;
struct wp_fractional_scale_v1;
struct wp_viewporter;
struct wp_viewport;

/* Positioning mode */
enum smenu_position {
    SMENU_POS_CENTER,
    SMENU_POS_CURSOR,
};

/* Item entry */
struct smenu_item {
    char *text;       /* Display name (always set) */
    char *output;     /* Output on selection; NULL = use text */
    char *icon_name;  /* Icon name from .desktop; NULL = no icon */
    char *icon_path;  /* Resolved icon file path; NULL = not resolved */
};

/* Fuzzy match result */
struct smenu_match {
    int item_index;
    int score;
    int match_positions[64];
    int match_count;
};

/* Configuration */
struct smenu_config {
    enum smenu_position position;

    char font_name[128];
    int  font_size;
    int  width;
    int  max_visible;
    int  padding;
    int  border_width;
    int  border_radius;

    float bg_color[4];
    float fg_color[4];
    float prompt_color[4];
    float input_color[4];
    float sel_bg_color[4];
    float sel_fg_color[4];
    float border_color[4];
    float match_color[4];

    char prompt[64];
    bool insensitive;
    int  height;
};

/* Output info */
struct smenu_output {
    struct wl_output *output;
    uint32_t name;
    int x;
    int y;
    int width;
    int height;
    int scale;
    struct smenu_output *next;
};

/* Wayland state */
struct smenu_wayland {
    struct wl_display    *display;
    struct wl_registry   *registry;
    struct wl_compositor *compositor;
    struct wl_shm        *shm;
    struct wl_seat       *seat;
    struct wl_keyboard   *keyboard;
    struct wl_pointer    *pointer;

    struct smenu_output *outputs;

    struct zwlr_layer_shell_v1   *layer_shell;
    struct zwlr_layer_surface_v1 *layer_surface;

    struct wp_fractional_scale_manager_v1 *frac_scale_mgr;
    struct wp_fractional_scale_v1         *frac_scale;
    struct wp_viewporter                  *viewporter;
    struct wp_viewport                    *viewport;

    struct wl_surface *surface;
    struct smenu_pool  pool;

    int width;
    int height;
    int scale_num;
    int buf_width;
    int buf_height;

    double pointer_x;
    double pointer_y;
    bool   pointer_ready;

    bool     configured;
    uint32_t configure_serial;
};

/* Input state */
struct smenu_input {
    struct xkb_context *xkb_ctx;
    struct xkb_keymap  *xkb_keymap;
    struct xkb_state   *xkb_state;

    int32_t  repeat_rate;
    int32_t  repeat_delay;
    uint32_t repeat_key;
    uint64_t repeat_next;
};

/* Top-level application state */
struct smenu_state {
    struct smenu_config  config;
    struct smenu_wayland wl;
    struct smenu_input   input;

    struct smenu_item *items;
    int     item_count;
    bool    launcher;

    struct smenu_match *matches;
    int    match_count;

    int  selected;
    int  scroll_offset;
    bool running;
    bool cancelled;
    bool needs_render;
    bool timing;

    char query[512];
    int  query_len;
    int  cursor_pos;

    PangoFontDescription *font_desc;

    /* Cached menu geometry for mouse hit-testing (logical coords) */
    double menu_x;
    double menu_y;
    double menu_w;
    double menu_h;
    double items_y;
    int    item_height;

    /* Latched cursor position for cursor mode (set once on first render) */
    bool   cursor_locked;
    double cursor_lock_x;
    double cursor_lock_y;

    struct smenu_icon_cache icon_cache;
};

#endif
