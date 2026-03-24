#ifndef SMENU_POOL_H
#define SMENU_POOL_H

#include <stdbool.h>
#include <wayland-client.h>

struct smenu_buffer {
    struct wl_buffer *wl_buffer;
    void *data;
    int width;
    int height;
    int stride;
    bool busy;
};

struct smenu_pool {
    struct smenu_buffer buffers[2];
};

struct smenu_buffer *pool_get_buffer(struct smenu_pool *pool,
                                     struct wl_shm *shm,
                                     int width, int height);

void pool_destroy(struct smenu_pool *pool);

#endif
