#include "icons.h"
#include "smenu.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#ifdef HAVE_LIBRSVG
#include <librsvg/rsvg.h>
#endif

/* --- Theme detection --- */

static char *detect_theme(void)
{
    char path[512];
    const char *xdg = getenv("XDG_CONFIG_HOME");

    if (xdg) {
        snprintf(path, sizeof(path), "%s/gtk-3.0/settings.ini", xdg);
    } else {
        const char *home = getenv("HOME");
        if (!home) {
            return NULL;
        }
        snprintf(path, sizeof(path), "%s/.config/gtk-3.0/settings.ini", home);
    }

    FILE *f = fopen(path, "r");
    if (!f) {
        return NULL;
    }

    char line[512];
    char *theme = NULL;

    while (fgets(line, (int)sizeof(line), f)) {
        /* Find key start (skip whitespace) */
        int offset = 0;
        while (line[offset] == ' ' || line[offset] == '\t') {
            offset++;
        }

        if (strncmp(line + offset, "gtk-icon-theme-name", 19) != 0) {
            continue;
        }

        char *eq = strchr(line + offset, '=');
        if (!eq) {
            continue;
        }
        eq++;
        while (*eq == ' ' || *eq == '\t') {
            eq++;
        }

        /* Trim trailing whitespace/newline */
        char *end = eq + strlen(eq) - 1;
        while (end > eq && (*end == '\n' || *end == '\r' ||
                            *end == ' ' || *end == '\t')) {
            *end-- = '\0';
        }

        if (*eq != '\0') {
            theme = strdup(eq);
        }
        break;
    }

    fclose(f);
    return theme;
}

/* --- Path resolution --- */

static bool try_path(char *buf, size_t bufsize, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, bufsize, fmt, ap);
    va_end(ap);
    return access(buf, R_OK) == 0;
}

static char *resolve_icon(const char *name, const char *theme, int size)
{
    if (!name || name[0] == '\0') {
        return NULL;
    }

    /* Absolute path */
    if (name[0] == '/') {
        if (access(name, R_OK) == 0) {
            return strdup(name);
        }
        return NULL;
    }

    char buf[1024];
    static const int sizes[] = {48, 64, 128, 96, 256, 32, 512};
    static const char *exts[] = {".svg", ".png"};
    int nsizes = (int)(sizeof(sizes) / sizeof(sizes[0]));
    int nexts = (int)(sizeof(exts) / sizeof(exts[0]));

    /* Requested size first, then fallback sizes */
    int try_sizes[8];
    int ntry = 0;
    try_sizes[ntry++] = size;
    for (int i = 0; i < nsizes && ntry < 8; i++) {
        if (sizes[i] != size) {
            try_sizes[ntry++] = sizes[i];
        }
    }

    /* Search theme, then hicolor */
    const char *themes[2];
    int nthemes = 0;
    if (theme) {
        themes[nthemes++] = theme;
    }
    themes[nthemes++] = "hicolor";

    for (int t = 0; t < nthemes; t++) {
        for (int s = 0; s < ntry; s++) {
            for (int e = 0; e < nexts; e++) {
                if (try_path(buf, sizeof(buf),
                             "/usr/share/icons/%s/%dx%d/apps/%s%s",
                             themes[t], try_sizes[s], try_sizes[s],
                             name, exts[e])) {
                    return strdup(buf);
                }
            }
        }
        /* Scalable */
        if (try_path(buf, sizeof(buf),
                     "/usr/share/icons/%s/scalable/apps/%s.svg",
                     themes[t], name)) {
            return strdup(buf);
        }
    }

    /* Pixmaps fallback */
    for (int e = 0; e < nexts; e++) {
        if (try_path(buf, sizeof(buf),
                     "/usr/share/pixmaps/%s%s", name, exts[e])) {
            return strdup(buf);
        }
    }

    return NULL;
}

void icon_resolve_all(struct smenu_item *items, int count)
{
    char *theme = detect_theme();

    for (int i = 0; i < count; i++) {
        if (items[i].icon_name) {
            items[i].icon_path = resolve_icon(items[i].icon_name,
                                              theme, 48);
        }
    }

    free(theme);
}

/* --- Surface loading --- */

static cairo_surface_t *load_png(const char *path, int size)
{
    cairo_surface_t *raw = cairo_image_surface_create_from_png(path);
    if (cairo_surface_status(raw) != CAIRO_STATUS_SUCCESS) {
        cairo_surface_destroy(raw);
        return NULL;
    }

    int raw_w = cairo_image_surface_get_width(raw);
    int raw_h = cairo_image_surface_get_height(raw);

    if (raw_w == size && raw_h == size) {
        return raw;
    }

    cairo_surface_t *scaled = cairo_image_surface_create(
        CAIRO_FORMAT_ARGB32, size, size);
    cairo_t *cr = cairo_create(scaled);
    cairo_scale(cr, (double)size / (double)raw_w,
                (double)size / (double)raw_h);
    cairo_set_source_surface(cr, raw, 0, 0);
    cairo_paint(cr);
    cairo_destroy(cr);
    cairo_surface_destroy(raw);

    return scaled;
}

#ifdef HAVE_LIBRSVG
static cairo_surface_t *load_svg(const char *path, int size)
{
    RsvgHandle *handle = rsvg_handle_new_from_file(path, NULL);
    if (!handle) {
        return NULL;
    }

    cairo_surface_t *surface = cairo_image_surface_create(
        CAIRO_FORMAT_ARGB32, size, size);
    cairo_t *cr = cairo_create(surface);

    RsvgRectangle viewport = {0, 0, (double)size, (double)size};
    rsvg_handle_render_document(handle, cr, &viewport, NULL);

    cairo_destroy(cr);
    g_object_unref(handle);

    return surface;
}
#endif

cairo_surface_t *icon_load_surface(const char *path, int size)
{
    if (!path) {
        return NULL;
    }

    size_t len = strlen(path);

#ifdef HAVE_LIBRSVG
    if (len > 4 && strcmp(path + len - 4, ".svg") == 0) {
        return load_svg(path, size);
    }
#endif

    if (len > 4 && strcmp(path + len - 4, ".png") == 0) {
        return load_png(path, size);
    }

    /* Try as PNG by default */
    return load_png(path, size);
}

/* --- Icon cache --- */

void icon_cache_init(struct smenu_icon_cache *cache, int item_count,
                     int small_size, int preview_size)
{
    cache->capacity = item_count;
    cache->small_size = small_size;
    cache->preview_size = preview_size;
    cache->preview = NULL;
    cache->preview_index = -1;

    if (item_count > 0) {
        cache->small = calloc((size_t)item_count,
                              sizeof(cairo_surface_t *));
    } else {
        cache->small = NULL;
    }
}

cairo_surface_t *icon_cache_get_small(struct smenu_icon_cache *cache,
                                      const struct smenu_item *items,
                                      int item_index)
{
    if (item_index < 0 || item_index >= cache->capacity) {
        return NULL;
    }

    if (cache->small[item_index]) {
        return cache->small[item_index];
    }

    if (!items[item_index].icon_path) {
        return NULL;
    }

    cache->small[item_index] = icon_load_surface(
        items[item_index].icon_path, cache->small_size);

    return cache->small[item_index];
}

cairo_surface_t *icon_cache_get_preview(struct smenu_icon_cache *cache,
                                        const struct smenu_item *items,
                                        int item_index)
{
    if (item_index < 0 || item_index >= cache->capacity) {
        return NULL;
    }

    if (cache->preview_index == item_index && cache->preview) {
        return cache->preview;
    }

    if (cache->preview) {
        cairo_surface_destroy(cache->preview);
        cache->preview = NULL;
    }
    cache->preview_index = item_index;

    if (!items[item_index].icon_path) {
        return NULL;
    }

    cache->preview = icon_load_surface(
        items[item_index].icon_path, cache->preview_size);

    return cache->preview;
}

void icon_cache_destroy(struct smenu_icon_cache *cache)
{
    if (cache->small) {
        for (int i = 0; i < cache->capacity; i++) {
            if (cache->small[i]) {
                cairo_surface_destroy(cache->small[i]);
            }
        }
        free(cache->small);
        cache->small = NULL;
    }

    if (cache->preview) {
        cairo_surface_destroy(cache->preview);
        cache->preview = NULL;
    }
}
