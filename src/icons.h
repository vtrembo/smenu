#ifndef SMENU_ICONS_H
#define SMENU_ICONS_H

#include <cairo.h>

struct smenu_item;

/* Resolve icon paths for all items that have icon_name set. */
void icon_resolve_all(struct smenu_item *items, int count);

/* Load an icon (SVG or PNG) as a Cairo surface scaled to the given size.
 * Returns NULL on failure. Caller owns the surface. */
cairo_surface_t *icon_load_surface(const char *path, int size);

/* Icon surface cache for rendering */
struct smenu_icon_cache {
    cairo_surface_t **small;
    int small_size;
    int capacity;
    cairo_surface_t *preview;
    int preview_index;
    int preview_size;
};

void icon_cache_init(struct smenu_icon_cache *cache, int item_count,
                     int small_size, int preview_size);
cairo_surface_t *icon_cache_get_small(struct smenu_icon_cache *cache,
                                      const struct smenu_item *items,
                                      int item_index);
cairo_surface_t *icon_cache_get_preview(struct smenu_icon_cache *cache,
                                        const struct smenu_item *items,
                                        int item_index);
void icon_cache_destroy(struct smenu_icon_cache *cache);

#endif
