#include "wayland.h"
#include "smenu.h"
#include "input.h"
#include "render.h"

#include "wlr-layer-shell-unstable-v1-client-protocol.h"
#include "fractional-scale-v1-client-protocol.h"
#include "viewporter-client-protocol.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* --- Output listeners --- */

static void output_geometry(void *data, struct wl_output *output,
                            int32_t x, int32_t y, int32_t pw, int32_t ph,
                            int32_t subpixel, const char *make,
                            const char *model, int32_t transform)
{
    struct smenu_output *out = data;
    out->x = x;
    out->y = y;
}

static void output_mode(void *data, struct wl_output *output,
                        uint32_t flags, int32_t width, int32_t height,
                        int32_t refresh)
{
    if (flags & WL_OUTPUT_MODE_CURRENT) {
        struct smenu_output *out = data;
        out->width = width;
        out->height = height;
    }
}

static void output_done(void *data, struct wl_output *output)
{
    (void)data;
    (void)output;
}

static void output_scale(void *data, struct wl_output *output, int32_t factor)
{
    struct smenu_output *out = data;
    out->scale = factor;
}

static void output_name(void *data, struct wl_output *output, const char *name)
{
    (void)data;
    (void)output;
    (void)name;
}

static void output_description(void *data, struct wl_output *output,
                               const char *description)
{
    (void)data;
    (void)output;
    (void)description;
}

static const struct wl_output_listener output_listener = {
    .geometry = output_geometry,
    .mode = output_mode,
    .done = output_done,
    .scale = output_scale,
    .name = output_name,
    .description = output_description,
};

/* --- Pointer listeners --- */

static void pointer_enter(void *data, struct wl_pointer *pointer,
                          uint32_t serial, struct wl_surface *surface,
                          wl_fixed_t sx, wl_fixed_t sy)
{
    struct smenu_state *state = data;
    state->wl.pointer_x = wl_fixed_to_double(sx);
    state->wl.pointer_y = wl_fixed_to_double(sy);
    state->wl.pointer_ready = true;

    state->needs_render = true;
}

static void pointer_leave(void *data, struct wl_pointer *pointer,
                          uint32_t serial, struct wl_surface *surface)
{
    (void)data;
    (void)pointer;
    (void)serial;
    (void)surface;
}

static void pointer_motion(void *data, struct wl_pointer *pointer,
                           uint32_t time, wl_fixed_t sx, wl_fixed_t sy)
{
    struct smenu_state *state = data;
    state->wl.pointer_x = wl_fixed_to_double(sx);
    state->wl.pointer_y = wl_fixed_to_double(sy);

    /* Check if pointer is over an item and update hover selection */
    double py = state->wl.pointer_y;
    if (state->item_height > 0 &&
        py >= state->items_y &&
        py < state->items_y + (double)(state->config.max_visible * state->item_height)) {
        int idx = (int)((py - state->items_y) / (double)state->item_height);
        int mi = state->scroll_offset + idx;
        if (mi >= 0 && mi < state->match_count && mi != state->selected) {
            state->selected = mi;
            state->needs_render = true;
        }
    }
}

static void pointer_button(void *data, struct wl_pointer *pointer,
                           uint32_t serial, uint32_t time,
                           uint32_t button, uint32_t btn_state)
{
    if (btn_state != WL_POINTER_BUTTON_STATE_PRESSED) {
        return;
    }

    struct smenu_state *state = data;
    double px = state->wl.pointer_x;
    double py = state->wl.pointer_y;

    /* Check if click is inside the item list area */
    if (state->item_height > 0 &&
        px >= state->menu_x && px < state->menu_x + state->menu_w &&
        py >= state->items_y &&
        py < state->items_y + (double)(state->config.max_visible * state->item_height)) {
        int idx = (int)((py - state->items_y) / (double)state->item_height);
        int mi = state->scroll_offset + idx;
        if (mi >= 0 && mi < state->match_count) {
            state->selected = mi;
            state->running = false;
            return;
        }
    }

    /* Click outside menu = cancel */
    if (px < state->menu_x || px > state->menu_x + state->menu_w ||
        py < state->menu_y || py > state->menu_y + state->menu_h) {
        state->cancelled = true;
        state->running = false;
    }
}

static void pointer_axis(void *data, struct wl_pointer *pointer,
                         uint32_t time, uint32_t axis, wl_fixed_t value)
{
    struct smenu_state *state = data;
    if (axis == WL_POINTER_AXIS_VERTICAL_SCROLL) {
        double scroll = wl_fixed_to_double(value);
        if (scroll > 0 && state->selected < state->match_count - 1) {
            state->selected++;
            state->needs_render = true;
        } else if (scroll < 0 && state->selected > 0) {
            state->selected--;
            state->needs_render = true;
        }
        /* Keep selected in visible range */
        if (state->selected < state->scroll_offset) {
            state->scroll_offset = state->selected;
        }
        int visible = state->config.max_visible;
        if (state->selected >= state->scroll_offset + visible) {
            state->scroll_offset = state->selected - visible + 1;
        }
    }
}

static void pointer_frame(void *data, struct wl_pointer *pointer)
{
    (void)data;
    (void)pointer;
}

static void pointer_axis_source(void *data, struct wl_pointer *pointer,
                                uint32_t axis_source)
{
    (void)data;
    (void)pointer;
    (void)axis_source;
}

static void pointer_axis_stop(void *data, struct wl_pointer *pointer,
                              uint32_t time, uint32_t axis)
{
    (void)data;
    (void)pointer;
    (void)time;
    (void)axis;
}

static void pointer_axis_discrete(void *data, struct wl_pointer *pointer,
                                  uint32_t axis, int32_t discrete)
{
    (void)data;
    (void)pointer;
    (void)axis;
    (void)discrete;
}

static const struct wl_pointer_listener pointer_listener = {
    .enter = pointer_enter,
    .leave = pointer_leave,
    .motion = pointer_motion,
    .button = pointer_button,
    .axis = pointer_axis,
    .frame = pointer_frame,
    .axis_source = pointer_axis_source,
    .axis_stop = pointer_axis_stop,
    .axis_discrete = pointer_axis_discrete,
};

/* --- Keyboard listeners --- */

static void keyboard_keymap(void *data, struct wl_keyboard *keyboard,
                            uint32_t format, int32_t fd, uint32_t size)
{
    struct smenu_state *state = data;
    input_handle_keymap(state, format, fd, size);
}

static void keyboard_enter(void *data, struct wl_keyboard *keyboard,
                           uint32_t serial, struct wl_surface *surface,
                           struct wl_array *keys)
{
    (void)data;
    (void)keyboard;
    (void)serial;
    (void)surface;
    (void)keys;
}

static void keyboard_leave(void *data, struct wl_keyboard *keyboard,
                           uint32_t serial, struct wl_surface *surface)
{
    (void)data;
    (void)keyboard;
    (void)serial;
    (void)surface;
}

static void keyboard_key(void *data, struct wl_keyboard *keyboard,
                         uint32_t serial, uint32_t time,
                         uint32_t key, uint32_t key_state)
{
    struct smenu_state *state = data;
    input_handle_key(state, key, key_state);
}

static void keyboard_modifiers(void *data, struct wl_keyboard *keyboard,
                               uint32_t serial, uint32_t mods_depressed,
                               uint32_t mods_latched, uint32_t mods_locked,
                               uint32_t group)
{
    struct smenu_state *state = data;
    input_handle_modifiers(state, mods_depressed, mods_latched,
                           mods_locked, group);
}

static void keyboard_repeat_info(void *data, struct wl_keyboard *keyboard,
                                 int32_t rate, int32_t delay)
{
    struct smenu_state *state = data;
    state->input.repeat_rate = rate;
    state->input.repeat_delay = delay;
}

static const struct wl_keyboard_listener keyboard_listener = {
    .keymap = keyboard_keymap,
    .enter = keyboard_enter,
    .leave = keyboard_leave,
    .key = keyboard_key,
    .modifiers = keyboard_modifiers,
    .repeat_info = keyboard_repeat_info,
};

/* --- Seat listener --- */

static void seat_capabilities(void *data, struct wl_seat *seat,
                              uint32_t capabilities)
{
    struct smenu_state *state = data;

    if (capabilities & WL_SEAT_CAPABILITY_KEYBOARD) {
        state->wl.keyboard = wl_seat_get_keyboard(seat);
        wl_keyboard_add_listener(state->wl.keyboard, &keyboard_listener, state);
    }

    if (capabilities & WL_SEAT_CAPABILITY_POINTER) {
        state->wl.pointer = wl_seat_get_pointer(seat);
        wl_pointer_add_listener(state->wl.pointer, &pointer_listener, state);
    }
}

static void seat_name(void *data, struct wl_seat *seat, const char *name)
{
    (void)data;
    (void)seat;
    (void)name;
}

static const struct wl_seat_listener seat_listener = {
    .capabilities = seat_capabilities,
    .name = seat_name,
};

/* --- Layer surface listeners --- */

static void layer_surface_configure(void *data,
                                    struct zwlr_layer_surface_v1 *surface,
                                    uint32_t serial, uint32_t width,
                                    uint32_t height)
{
    struct smenu_state *state = data;
    state->wl.width = (int)width;
    state->wl.height = (int)height;
    state->wl.configure_serial = serial;
    state->wl.configured = true;

    zwlr_layer_surface_v1_ack_configure(surface, serial);

    int scale = state->wl.scale_num > 0 ? state->wl.scale_num : 120;
    state->wl.buf_width  = ((int)width * scale + 60) / 120;
    state->wl.buf_height = ((int)height * scale + 60) / 120;

    if (state->wl.viewport) {
        wp_viewport_set_destination(state->wl.viewport,
                                    (int32_t)width, (int32_t)height);
    }

    state->needs_render = true;
}

static void layer_surface_closed(void *data,
                                 struct zwlr_layer_surface_v1 *surface)
{
    (void)surface;
    struct smenu_state *state = data;
    state->running = false;
}

static const struct zwlr_layer_surface_v1_listener layer_surface_listener = {
    .configure = layer_surface_configure,
    .closed = layer_surface_closed,
};

/* --- Fractional scale listener --- */

static void fractional_scale_preferred(
    void *data,
    struct wp_fractional_scale_v1 *frac_scale,
    uint32_t scale)
{
    struct smenu_state *state = data;
    state->wl.scale_num = (int)scale;
}

static const struct wp_fractional_scale_v1_listener frac_scale_listener = {
    .preferred_scale = fractional_scale_preferred,
};

/* --- Registry --- */

static void registry_global(void *data, struct wl_registry *registry,
                            uint32_t name, const char *interface,
                            uint32_t version)
{
    struct smenu_state *state = data;
    struct smenu_wayland *wl = &state->wl;

    if (strcmp(interface, wl_compositor_interface.name) == 0) {
        wl->compositor = wl_registry_bind(registry, name,
                                           &wl_compositor_interface, 4);
    } else if (strcmp(interface, wl_shm_interface.name) == 0) {
        wl->shm = wl_registry_bind(registry, name, &wl_shm_interface, 1);
    } else if (strcmp(interface, wl_seat_interface.name) == 0) {
        wl->seat = wl_registry_bind(registry, name, &wl_seat_interface, 7);
        wl_seat_add_listener(wl->seat, &seat_listener, state);
    } else if (strcmp(interface, wl_output_interface.name) == 0) {
        struct wl_output *output = wl_registry_bind(registry, name,
                                                     &wl_output_interface, 4);
        struct smenu_output *out = calloc(1, sizeof(*out));
        if (out) {
            out->output = output;
            out->name = name;
            out->scale = 1;
            out->next = wl->outputs;
            wl->outputs = out;
            wl_output_add_listener(output, &output_listener, out);
        }
    } else if (strcmp(interface, zwlr_layer_shell_v1_interface.name) == 0) {
        wl->layer_shell = wl_registry_bind(registry, name,
                                            &zwlr_layer_shell_v1_interface, 3);
    } else if (strcmp(interface,
               wp_fractional_scale_manager_v1_interface.name) == 0) {
        wl->frac_scale_mgr = wl_registry_bind(
            registry, name,
            &wp_fractional_scale_manager_v1_interface, 1);
    } else if (strcmp(interface, wp_viewporter_interface.name) == 0) {
        wl->viewporter = wl_registry_bind(registry, name,
                                           &wp_viewporter_interface, 1);
    }
}

static void registry_global_remove(void *data, struct wl_registry *registry,
                                   uint32_t name)
{
    (void)data;
    (void)registry;
    (void)name;
}

static const struct wl_registry_listener registry_listener = {
    .global = registry_global,
    .global_remove = registry_global_remove,
};

/* --- Public API --- */

void wayland_init(struct smenu_state *state)
{
    struct smenu_wayland *wl = &state->wl;

    wl->display = wl_display_connect(NULL);
    if (!wl->display) {
        fprintf(stderr, "smenu: cannot connect to Wayland display\n");
        exit(1);
    }

    wl->registry = wl_display_get_registry(wl->display);
    wl_registry_add_listener(wl->registry, &registry_listener, state);
    wl_display_roundtrip(wl->display);
    wl_display_roundtrip(wl->display);

    if (!wl->compositor || !wl->shm || !wl->layer_shell) {
        fprintf(stderr, "smenu: missing required Wayland globals "
                        "(compositor, shm, or layer-shell)\n");
        exit(1);
    }
}

void wayland_create_surface(struct smenu_state *state)
{
    struct smenu_wayland *wl = &state->wl;

    wl->surface = wl_compositor_create_surface(wl->compositor);

    wl->layer_surface = zwlr_layer_shell_v1_get_layer_surface(
        wl->layer_shell, wl->surface, NULL,
        ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY, "smenu");

    /* Full-screen surface for both modes */
    zwlr_layer_surface_v1_set_anchor(wl->layer_surface,
        ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP |
        ZWLR_LAYER_SURFACE_V1_ANCHOR_BOTTOM |
        ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT |
        ZWLR_LAYER_SURFACE_V1_ANCHOR_RIGHT);
    zwlr_layer_surface_v1_set_exclusive_zone(wl->layer_surface, -1);
    zwlr_layer_surface_v1_set_keyboard_interactivity(wl->layer_surface,
        ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_EXCLUSIVE);

    zwlr_layer_surface_v1_add_listener(wl->layer_surface,
                                        &layer_surface_listener, state);

    if (wl->frac_scale_mgr) {
        wl->frac_scale = wp_fractional_scale_manager_v1_get_fractional_scale(
            wl->frac_scale_mgr, wl->surface);
        wp_fractional_scale_v1_add_listener(wl->frac_scale,
                                             &frac_scale_listener, state);
    }

    if (wl->viewporter) {
        wl->viewport = wp_viewporter_get_viewport(wl->viewporter,
                                                    wl->surface);
    }

    wl_surface_commit(wl->surface);
    wl_display_roundtrip(wl->display);
}

void wayland_destroy(struct smenu_state *state)
{
    struct smenu_wayland *wl = &state->wl;

    pool_destroy(&wl->pool);

    if (wl->viewport) {
        wp_viewport_destroy(wl->viewport);
    }
    if (wl->frac_scale) {
        wp_fractional_scale_v1_destroy(wl->frac_scale);
    }
    if (wl->layer_surface) {
        zwlr_layer_surface_v1_destroy(wl->layer_surface);
    }
    if (wl->surface) {
        wl_surface_destroy(wl->surface);
    }
    if (wl->keyboard) {
        wl_keyboard_destroy(wl->keyboard);
    }
    if (wl->pointer) {
        wl_pointer_destroy(wl->pointer);
    }

    /* Free outputs */
    struct smenu_output *out = wl->outputs;
    while (out) {
        struct smenu_output *next = out->next;
        wl_output_destroy(out->output);
        free(out);
        out = next;
    }

    if (wl->seat) {
        wl_seat_destroy(wl->seat);
    }
    if (wl->layer_shell) {
        zwlr_layer_shell_v1_destroy(wl->layer_shell);
    }
    if (wl->frac_scale_mgr) {
        wp_fractional_scale_manager_v1_destroy(wl->frac_scale_mgr);
    }
    if (wl->viewporter) {
        wp_viewporter_destroy(wl->viewporter);
    }
    if (wl->shm) {
        wl_shm_destroy(wl->shm);
    }
    if (wl->compositor) {
        wl_compositor_destroy(wl->compositor);
    }
    if (wl->registry) {
        wl_registry_destroy(wl->registry);
    }
    if (wl->display) {
        wl_display_disconnect(wl->display);
    }
}
