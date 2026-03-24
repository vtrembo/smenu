#include "pool.h"

#include <sys/mman.h>
#include <unistd.h>

static void buffer_release(void *data, struct wl_buffer *wl_buffer)
{
    (void)wl_buffer;
    struct smenu_buffer *buf = data;
    buf->busy = false;
}

static const struct wl_buffer_listener buffer_listener = {
    .release = buffer_release,
};

static void buffer_destroy(struct smenu_buffer *buf)
{
    if (buf->wl_buffer) {
        wl_buffer_destroy(buf->wl_buffer);
        buf->wl_buffer = NULL;
    }
    if (buf->data) {
        munmap(buf->data, (size_t)buf->stride * (size_t)buf->height);
        buf->data = NULL;
    }
    buf->width = 0;
    buf->height = 0;
    buf->stride = 0;
    buf->busy = false;
}

static bool buffer_create(struct smenu_buffer *buf, struct wl_shm *shm,
                           int width, int height)
{
    int stride = width * 4;
    size_t size = (size_t)stride * (size_t)height;

    int fd = memfd_create("smenu-shm", MFD_CLOEXEC);
    if (fd < 0) {
        return false;
    }

    if (ftruncate(fd, (off_t)size) < 0) {
        close(fd);
        return false;
    }

    void *data = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (data == MAP_FAILED) {
        close(fd);
        return false;
    }

    struct wl_shm_pool *pool = wl_shm_create_pool(shm, fd, (int32_t)size);
    close(fd);

    buf->wl_buffer = wl_shm_pool_create_buffer(pool, 0, width, height,
                                                 stride, WL_SHM_FORMAT_ARGB8888);
    wl_shm_pool_destroy(pool);

    wl_buffer_add_listener(buf->wl_buffer, &buffer_listener, buf);

    buf->data = data;
    buf->width = width;
    buf->height = height;
    buf->stride = stride;
    buf->busy = false;

    return true;
}

struct smenu_buffer *pool_get_buffer(struct smenu_pool *pool,
                                     struct wl_shm *shm,
                                     int width, int height)
{
    for (int i = 0; i < 2; i++) {
        struct smenu_buffer *buf = &pool->buffers[i];

        if (buf->busy) {
            continue;
        }

        if (buf->wl_buffer && buf->width == width && buf->height == height) {
            return buf;
        }

        buffer_destroy(buf);

        if (buffer_create(buf, shm, width, height)) {
            return buf;
        }

        return NULL;
    }

    return NULL;
}

void pool_destroy(struct smenu_pool *pool)
{
    for (int i = 0; i < 2; i++) {
        buffer_destroy(&pool->buffers[i]);
    }
}
