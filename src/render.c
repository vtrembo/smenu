#include "render.h"
#include "icons.h"
#include "smenu.h"

#include <cairo.h>
#include <math.h>
#include <pango/pangocairo.h>

static void set_color(cairo_t *cr, const float c[4])
{
    cairo_set_source_rgba(cr, (double)c[0], (double)c[1],
                          (double)c[2], (double)c[3]);
}

static void draw_rounded_rect(cairo_t *cr, double x, double y,
                              double w, double h, double r)
{
    if (r <= 0) {
        cairo_rectangle(cr, x, y, w, h);
        return;
    }

    cairo_new_sub_path(cr);
    cairo_arc(cr, x + w - r, y + r, r, -M_PI / 2.0, 0);
    cairo_arc(cr, x + w - r, y + h - r, r, 0, M_PI / 2.0);
    cairo_arc(cr, x + r, y + h - r, r, M_PI / 2.0, M_PI);
    cairo_arc(cr, x + r, y + r, r, M_PI, 3.0 * M_PI / 2.0);
    cairo_close_path(cr);
}

static int compute_item_height(struct smenu_state *state, cairo_t *cr)
{
    PangoLayout *layout = pango_cairo_create_layout(cr);
    pango_layout_set_font_description(layout, state->font_desc);
    pango_layout_set_text(layout, "Ay", -1);

    int text_h = 0;
    pango_layout_get_pixel_size(layout, NULL, &text_h);
    g_object_unref(layout);

    return text_h + state->config.padding;
}

static int compute_menu_height(struct smenu_state *state, int item_height)
{
    /* Explicit height in pixels = fixed */
    if (state->config.height > 0) {
        return state->config.height;
    }

    /* Dynamic: shrink to match count */
    int vis = state->match_count < state->config.max_visible
              ? state->match_count : state->config.max_visible;
    if (vis == 0) {
        vis = 1;
    }

    int input_area = item_height + state->config.padding;
    int items_area = vis * item_height;

    return input_area + items_area + state->config.padding * 2 +
           state->config.border_width * 2;
}

static void draw_background(cairo_t *cr, struct smenu_state *state,
                            double x, double y, double w, double h)
{
    /* Fill */
    set_color(cr, state->config.bg_color);
    draw_rounded_rect(cr, x, y, w, h, (double)state->config.border_radius);
    cairo_fill(cr);

    /* Border */
    if (state->config.border_width > 0) {
        set_color(cr, state->config.border_color);
        double bw = (double)state->config.border_width;
        draw_rounded_rect(cr, x + bw / 2.0, y + bw / 2.0,
                          w - bw, h - bw, (double)state->config.border_radius);
        cairo_set_line_width(cr, bw);
        cairo_stroke(cr);
    }
}

static void draw_input_field(cairo_t *cr, struct smenu_state *state,
                             double x, double y, double w, int item_height)
{
    PangoLayout *layout = pango_cairo_create_layout(cr);
    pango_layout_set_font_description(layout, state->font_desc);

    int text_h = 0;
    pango_layout_set_text(layout, "Ay", -1);
    pango_layout_get_pixel_size(layout, NULL, &text_h);

    double text_y = y + ((double)item_height - (double)text_h) / 2.0;

    /* Draw prompt */
    set_color(cr, state->config.prompt_color);
    pango_layout_set_text(layout, state->config.prompt, -1);
    cairo_move_to(cr, x, text_y);
    pango_cairo_show_layout(cr, layout);

    int prompt_w = 0;
    pango_layout_get_pixel_size(layout, &prompt_w, NULL);
    double input_x = x + (double)prompt_w;

    /* Draw query text */
    set_color(cr, state->config.input_color);
    if (state->query_len > 0) {
        pango_layout_set_text(layout, state->query, state->query_len);
        cairo_move_to(cr, input_x, text_y);
        pango_cairo_show_layout(cr, layout);
    }

    /* Draw cursor */
    int cursor_x_offset = 0;
    if (state->cursor_pos > 0) {
        pango_layout_set_text(layout, state->query, state->cursor_pos);
        pango_layout_get_pixel_size(layout, &cursor_x_offset, NULL);
    }

    set_color(cr, state->config.input_color);
    double cx = input_x + (double)cursor_x_offset;
    cairo_set_line_width(cr, 2.0);
    cairo_move_to(cr, cx, text_y);
    cairo_line_to(cr, cx, text_y + (double)text_h);
    cairo_stroke(cr);

    /* Draw separator line */
    set_color(cr, state->config.border_color);
    cairo_set_line_width(cr, 1.0);
    double sep_y = y + (double)item_height + (double)state->config.padding / 2.0;
    cairo_move_to(cr, x, sep_y);
    cairo_line_to(cr, x + w, sep_y);
    cairo_stroke(cr);

    g_object_unref(layout);
}

static void draw_item(cairo_t *cr, struct smenu_state *state,
                      int match_index, double x, double y, double w,
                      int item_height, bool selected)
{
    struct smenu_match *m = &state->matches[match_index];
    const char *text = state->items[m->item_index].text;

    if (selected) {
        set_color(cr, state->config.sel_bg_color);
        draw_rounded_rect(cr, x - 4, y, w + 8, (double)item_height, 4);
        cairo_fill(cr);
    }

    /* Draw icon in launcher mode */
    double text_x = x;
    double text_w = w;
    if (state->launcher) {
        int icon_sz = item_height - 6;
        cairo_surface_t *icon = icon_cache_get_small(
            &state->icon_cache, state->items, m->item_index);
        if (icon) {
            int iw = cairo_image_surface_get_width(icon);
            double scale = (double)icon_sz / (double)iw;
            double icon_y = y + ((double)item_height - (double)icon_sz) / 2.0;
            cairo_save(cr);
            cairo_translate(cr, text_x, icon_y);
            cairo_scale(cr, scale, scale);
            cairo_set_source_surface(cr, icon, 0, 0);
            cairo_paint(cr);
            cairo_restore(cr);
        }
        text_x += (double)icon_sz + 8.0;
        text_w -= (double)icon_sz + 8.0;
    }

    PangoLayout *layout = pango_cairo_create_layout(cr);
    pango_layout_set_font_description(layout, state->font_desc);
    pango_layout_set_text(layout, text, -1);
    pango_layout_set_width(layout, (int)(text_w * PANGO_SCALE));
    pango_layout_set_ellipsize(layout, PANGO_ELLIPSIZE_END);

    /* Highlight matched characters */
    if (m->match_count > 0 && state->query_len > 0) {
        PangoAttrList *attrs = pango_attr_list_new();
        for (int i = 0; i < m->match_count && i < 64; i++) {
            int byte_pos = m->match_positions[i];
            /* Determine byte length of this char */
            unsigned char c = (unsigned char)text[byte_pos];
            int clen = 1;
            if (c >= 0xC0) { clen = 2; }
            if (c >= 0xE0) { clen = 3; }
            if (c >= 0xF0) { clen = 4; }

            PangoAttribute *attr = pango_attr_foreground_new(
                (guint16)(state->config.match_color[0] * 65535),
                (guint16)(state->config.match_color[1] * 65535),
                (guint16)(state->config.match_color[2] * 65535));
            attr->start_index = (guint)byte_pos;
            attr->end_index = (guint)(byte_pos + clen);
            pango_attr_list_insert(attrs, attr);
        }
        pango_layout_set_attributes(layout, attrs);
        pango_attr_list_unref(attrs);
    }

    int text_h = 0;
    pango_layout_get_pixel_size(layout, NULL, &text_h);
    double text_y = y + ((double)item_height - (double)text_h) / 2.0;

    if (selected) {
        set_color(cr, state->config.sel_fg_color);
    } else {
        set_color(cr, state->config.fg_color);
    }

    cairo_move_to(cr, text_x, text_y);
    pango_cairo_show_layout(cr, layout);
    g_object_unref(layout);
}

static void draw_scrollbar(cairo_t *cr, struct smenu_state *state,
                           double x, double y, double h)
{
    if (state->match_count <= state->config.max_visible) {
        return;
    }

    double track_w = 4;
    double thumb_ratio = (double)state->config.max_visible /
                         (double)state->match_count;
    double thumb_h = h * thumb_ratio;
    if (thumb_h < 20) {
        thumb_h = 20;
    }

    double scroll_ratio = (double)state->scroll_offset /
                          (double)(state->match_count - state->config.max_visible);
    double thumb_y = y + (h - thumb_h) * scroll_ratio;

    /* Track */
    set_color(cr, state->config.border_color);
    draw_rounded_rect(cr, x, y, track_w, h, 2);
    cairo_fill(cr);

    /* Thumb */
    set_color(cr, state->config.prompt_color);
    draw_rounded_rect(cr, x, thumb_y, track_w, thumb_h, 2);
    cairo_fill(cr);
}

static void draw_preview_icon(cairo_t *cr, struct smenu_state *state,
                              double mx, double my,
                              double menu_w, double menu_h)
{
    if (!state->launcher || state->match_count == 0 ||
        state->match_count > 5) {
        return;
    }

    int sel_item = state->matches[state->selected].item_index;
    cairo_surface_t *preview = icon_cache_get_preview(
        &state->icon_cache, state->items, sel_item);
    if (!preview) {
        return;
    }

    /* Preview occupies bottom 3/4 of the panel */
    double preview_zone_y = my + menu_h * 0.25;
    double preview_zone_h = menu_h * 0.75;

    int icon_w = cairo_image_surface_get_width(preview);
    double target_size = preview_zone_h * 0.70;
    if (target_size > menu_w * 0.70) {
        target_size = menu_w * 0.70;
    }

    double scale = target_size / (double)icon_w;
    double icon_x = mx + (menu_w - target_size) / 2.0;
    double icon_y = preview_zone_y + (preview_zone_h - target_size) / 2.0;

    cairo_save(cr);
    cairo_translate(cr, icon_x, icon_y);
    cairo_scale(cr, scale, scale);
    cairo_set_source_surface(cr, preview, 0, 0);
    cairo_paint_with_alpha(cr, 0.12);
    cairo_restore(cr);
}

void render_frame(struct smenu_state *state)
{
    struct smenu_wayland *wl = &state->wl;

    if (!wl->configured) {
        return;
    }

    struct smenu_buffer *buf = pool_get_buffer(&wl->pool, wl->shm,
                                                wl->buf_width, wl->buf_height);
    if (!buf) {
        return;
    }

    cairo_surface_t *cairo_surface = cairo_image_surface_create_for_data(
        buf->data, CAIRO_FORMAT_ARGB32,
        buf->width, buf->height, buf->stride);
    cairo_t *cr = cairo_create(cairo_surface);

    /* Scale for HiDPI */
    double scale_f = (double)(wl->scale_num > 0 ? wl->scale_num : 120) / 120.0;
    cairo_scale(cr, scale_f, scale_f);

    /* Clear to transparent */
    cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
    cairo_set_source_rgba(cr, 0, 0, 0, 0);
    cairo_paint(cr);
    cairo_set_operator(cr, CAIRO_OPERATOR_OVER);

    int item_height = compute_item_height(state, cr);
    int menu_w = state->config.width;
    int menu_h = compute_menu_height(state, item_height);

    /* Draw dim backdrop */
    cairo_set_source_rgba(cr, 0, 0, 0, 0.3);
    cairo_paint(cr);

    /* Compute menu position */
    double mx;
    double my;
    if (state->config.position == SMENU_POS_CENTER) {
        mx = ((double)wl->width - (double)menu_w) / 2.0;
        my = ((double)wl->height - (double)menu_h) / 2.0;
    } else {
        /* Latch cursor position on first render with pointer data */
        if (!state->cursor_locked && wl->pointer_ready) {
            state->cursor_lock_x = wl->pointer_x;
            state->cursor_lock_y = wl->pointer_y;
            state->cursor_locked = true;
        }

        if (state->cursor_locked) {
            mx = state->cursor_lock_x - (double)menu_w / 2.0;
            my = state->cursor_lock_y + 8;
        } else {
            /* Fallback to center until pointer position is available */
            mx = ((double)wl->width - (double)menu_w) / 2.0;
            my = ((double)wl->height - (double)menu_h) / 2.0;
        }

        /* Clamp to screen bounds */
        if (mx < 8) {
            mx = 8;
        }
        if (my < 8) {
            my = 8;
        }
        if (mx + (double)menu_w > (double)wl->width - 8) {
            mx = (double)wl->width - 8 - (double)menu_w;
        }
        if (my + (double)menu_h > (double)wl->height - 8) {
            my = (double)wl->height - 8 - (double)menu_h;
        }
    }

    draw_background(cr, state, mx, my, (double)menu_w, (double)menu_h);
    draw_preview_icon(cr, state, mx, my, (double)menu_w, (double)menu_h);

    double bw = (double)state->config.border_width;
    double pad = (double)state->config.padding;
    double content_x = mx + pad + bw;
    double content_y = my + pad + bw;
    double content_w = (double)menu_w - 2.0 * (pad + bw);

    draw_input_field(cr, state, content_x, content_y, content_w, item_height);
    double items_y = content_y + (double)item_height + pad;

    /* Store geometry for mouse hit-testing */
    state->menu_x = mx;
    state->menu_y = my;
    state->menu_w = (double)menu_w;
    state->menu_h = (double)menu_h;
    state->items_y = items_y;
    state->item_height = item_height;

    int vis = state->match_count < state->config.max_visible
              ? state->match_count : state->config.max_visible;

    for (int i = 0; i < vis; i++) {
        int mi = state->scroll_offset + i;
        if (mi >= state->match_count) {
            break;
        }
        bool sel = (mi == state->selected);
        draw_item(cr, state, mi,
                  content_x, items_y + (double)(i * item_height),
                  content_w, item_height, sel);
    }

    double scrollbar_x = mx + (double)menu_w - bw - 8;
    draw_scrollbar(cr, state, scrollbar_x, items_y,
                   (double)(vis * item_height));

    cairo_destroy(cr);
    cairo_surface_destroy(cairo_surface);

    wl_surface_attach(wl->surface, buf->wl_buffer, 0, 0);
    wl_surface_damage_buffer(wl->surface, 0, 0, buf->width, buf->height);
    wl_surface_commit(wl->surface);
    buf->busy = true;

    state->needs_render = false;
}
