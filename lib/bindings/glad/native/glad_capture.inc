#include <limits.h>

/* Copy within a single driver mapping. No driver pointer crosses the ABI.
 * Use the copy targets so VAO and pixel pack/unpack settings stay intact. */
static int mapped_bytes(GladGLContext *gl, GLuint name, int64_t offset, size_t count,
                        const uint8_t *source, void **out)
{
    if (!name || offset < 0 || count > INT_MAX || (!out && count && !source)) return -1;
    if (!gl || !gl->GetError || !gl->GetIntegerv || !gl->IsBuffer || !gl->BindBuffer ||
        !gl->GetBufferParameteri64v || !gl->GetBufferParameteriv ||
        !gl->MapBufferRange || !gl->UnmapBuffer) return -3;
    if (gl->GetError() != GL_NO_ERROR) return -2;
    GLboolean valid = gl->IsBuffer(name);
    if (gl->GetError() != GL_NO_ERROR) return -3;
    if (!valid) return -1;

    GLenum target = out ? GL_COPY_READ_BUFFER : GL_COPY_WRITE_BUFFER;
    GLint previous = 0, busy = 0;
    GLint64 capacity = 0;
    int status = -3;
    void *copy = NULL;
    // The target tokens double as the binding queries in OpenGL 3.1+.
    gl->GetIntegerv(target, &previous);
    if (gl->GetError() != GL_NO_ERROR) return -3;
    if ((GLuint)previous != name) {
        gl->BindBuffer(target, name);
        if (gl->GetError() != GL_NO_ERROR) return -3;
    }
    gl->GetBufferParameteri64v(target, GL_BUFFER_SIZE, &capacity);
    gl->GetBufferParameteriv(target, GL_BUFFER_MAPPED, &busy);
    if (gl->GetError() != GL_NO_ERROR) goto done;
    if (busy) {
        status = -4;
        goto done;
    }
    if (offset > capacity || (int64_t)count > capacity - offset) {
        status = -1;
        goto done;
    }
    if (!count) {
        status = 1;
        goto done;
    }
    if (out) {
        copy = malloc(count);
        if (!copy) {
            status = 0;
            goto done;
        }
    }
    void *ptr = gl->MapBufferRange(target, (GLintptr)offset, (GLsizeiptr)count,
                                   out ? GL_MAP_READ_BIT : GL_MAP_WRITE_BIT);
    GLenum error = gl->GetError();
    if (!ptr) goto done;
    if (error == GL_NO_ERROR) {
        if (out) memcpy(copy, ptr, count);
        else memcpy(ptr, source, count);
        status = 1;
    }
    GLboolean intact = gl->UnmapBuffer(target);
    if (gl->GetError() != GL_NO_ERROR || !intact) status = -5;

done:
    if ((GLuint)previous != name) {
        gl->BindBuffer(target, (GLuint)previous);
        if (gl->GetError() != GL_NO_ERROR && status != -5) status = -3;
    }
    if (status == 1 && out) *out = copy;
    else free(copy);
    return status;
}

XL_EXPORT int xl_gl_map_read(void *table, unsigned int buffer, int64_t offset, size_t count, void **out)
{
    if (!out) return -1;
    *out = NULL;
    return mapped_bytes(table, buffer, offset, count, NULL, out);
}

XL_EXPORT int xl_gl_map_write(void *table, unsigned int buffer, int64_t offset, const uint8_t *data, size_t count)
{
    return mapped_bytes(table, buffer, offset, count, data, NULL);
}

XL_EXPORT void xl_gl_framebuffer_size(void *handle, int *width, int *height)
{
    xl_gl_context *context = handle;
    glfwGetFramebufferSize(context->window, width, height);
}

/* The pack state is already tight and no PBO is bound. Keep the draw
 * framebuffer and the caller's per-FBO read source untouched. */
static GLenum read_texture_region(GladGLContext *gl, GLuint name, int level,
                                  int x, int y, int w, int h, void *dst)
{
#if defined(GL_VERSION_4_5) || defined(GL_ARB_get_texture_sub_image)
    if (gl->GetTextureSubImage) {
        gl->GetTextureSubImage(name, level, x, y, 0, w, h, 1, GL_RGBA, GL_UNSIGNED_BYTE, w * h * 4, dst);
        return gl->GetError();
    }
#endif
    GLint previous = 0;
    GLuint fbo = 0;
    gl->GetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &previous);
    GLenum error = gl->GetError();
    if (error != GL_NO_ERROR) return error;
    gl->GenFramebuffers(1, &fbo);
    error = gl->GetError();
    if (!fbo) return error == GL_NO_ERROR ? GL_INVALID_OPERATION : error;
    if (error == GL_NO_ERROR) {
        gl->BindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
        error = gl->GetError();
    }
    if (error == GL_NO_ERROR) {
        gl->FramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, name, level);
        error = gl->GetError();
    }
    if (error == GL_NO_ERROR) {
        GLenum state = gl->CheckFramebufferStatus(GL_READ_FRAMEBUFFER);
        error = gl->GetError();
        if (error == GL_NO_ERROR && state != GL_FRAMEBUFFER_COMPLETE) error = GL_INVALID_FRAMEBUFFER_OPERATION;
    }
    if (error == GL_NO_ERROR) {
        gl->ReadPixels(x, y, w, h, GL_RGBA, GL_UNSIGNED_BYTE, dst);
        error = gl->GetError();
    }
    gl->BindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)previous);
    gl->DeleteFramebuffers(1, &fbo);
    GLenum restored = gl->GetError();
    return error != GL_NO_ERROR ? error : restored;
}

/* A negative level selects the default back buffer. A texture read leaves
 * the read framebuffer and its GL_READ_BUFFER setting untouched. */
static int read_rgba_pixels(GladGLContext *gl, int level, GLuint region, int x, int y,
                            int width, int height, int top_down, void **pixels)
{
    size_t stride = (size_t)width * 4;
    unsigned char *dst = calloc((size_t)height, stride);
    if (!dst) return 0;

    GLint fbo = 0, buffer = 0, source = 0;
    const GLenum keys[] = {GL_PACK_ALIGNMENT, GL_PACK_ROW_LENGTH, GL_PACK_SKIP_ROWS,
                           GL_PACK_SKIP_PIXELS, GL_PACK_IMAGE_HEIGHT, GL_PACK_SKIP_IMAGES,
                           0x8758 /* GL_PACK_INVERT_MESA */};
    GLint saved[7] = {0};
    const GLint tight[] = {1, 0, 0, 0, 0, 0, 0};
    int count = glfwExtensionSupported("GL_MESA_pack_invert") ? 7 : 6;
    if (level < 0) gl->GetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &fbo);
    gl->GetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &buffer);
    for (int i = 0; i < count; ++i) gl->GetIntegerv(keys[i], &saved[i]);
    if (gl->GetError() != GL_NO_ERROR) {
        free(dst);
        return -3;
    }
    if (level < 0) {
        if (fbo) gl->BindFramebuffer(GL_READ_FRAMEBUFFER, 0);
        gl->GetIntegerv(GL_READ_BUFFER, &source);
        gl->ReadBuffer(GL_BACK);
    }
    if (buffer) gl->BindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    for (int i = 0; i < count; ++i)
        if (saved[i] != tight[i]) gl->PixelStorei(keys[i], tight[i]);
    GLenum error = gl->GetError();
    if (error == GL_NO_ERROR && region) {
        error = read_texture_region(gl, region, level, x, y, width, height, dst);
    } else if (error == GL_NO_ERROR) {
        if (level < 0)
            gl->ReadPixels(x, y, width, height, GL_RGBA, GL_UNSIGNED_BYTE, dst);
        else
            gl->GetTexImage(GL_TEXTURE_2D, level, GL_RGBA, GL_UNSIGNED_BYTE, dst);
        error = gl->GetError();
    }
    for (int i = 0; i < count; ++i)
        if (saved[i] != tight[i]) gl->PixelStorei(keys[i], saved[i]);
    if (buffer) gl->BindBuffer(GL_PIXEL_PACK_BUFFER, (GLuint)buffer);
    if (level < 0) gl->ReadBuffer((GLenum)source);
    if (fbo) gl->BindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)fbo);
    if (gl->GetError() != GL_NO_ERROR || error != GL_NO_ERROR) {
        free(dst);
        return -3;
    }

    if (top_down) {
        for (int row = 0; row < height / 2; ++row) {
            unsigned char *a = dst + (size_t)row * stride;
            unsigned char *b = dst + (size_t)(height - 1 - row) * stride;
            for (size_t i = 0; i < stride; ++i) {
                unsigned char value = a[i];
                a[i] = b[i];
                b[i] = value;
            }
        }
    }
    *pixels = dst;
    return 1;
}

/* A read from a window must not use the application's read FBO, pack buffer,
 * offsets or row stride. GL_READ_BUFFER belongs to the bound framebuffer. */
XL_EXPORT int xl_gl_back_rgba(void *handle, int x, int y, int width, int height,
                              int top_down, void **pixels)
{
    if (!pixels) return -1;
    *pixels = NULL;
    if (!handle || x < 0 || y < 0 || width < 1 || height < 1 || width > INT_MAX / 4 / height)
        return -1;
    int fb_width = 0, fb_height = 0;
    xl_gl_framebuffer_size(handle, &fb_width, &fb_height);
    if (width > fb_width || height > fb_height || x > fb_width - width || y > fb_height - height)
        return -1;

    GladGLContext *gl = xl_gl_table(handle);
    if (!gl) return -3;
    if (gl->GetError() != GL_NO_ERROR) return -2;
    return read_rgba_pixels(gl, -1, 0, x, y, width, height, top_down, pixels);
}

/* The caller restores the old binding even if the level query fails. */
static int bind_rgba_level(GladGLContext *gl, GLuint texture, int level, GLint *width, GLint *height)
{
    GLboolean valid = gl->IsTexture(texture);
    if (gl->GetError() != GL_NO_ERROR) return -3;
    if (!valid) return -1;
    /* Avoid creating a name, or looking up the previous level on a target mismatch. */
    gl->BindTexture(GL_TEXTURE_2D, texture);
    if (gl->GetError() != GL_NO_ERROR) return -3;
    GLint format = 0;
    gl->GetTexLevelParameteriv(GL_TEXTURE_2D, level, GL_TEXTURE_WIDTH, width);
    gl->GetTexLevelParameteriv(GL_TEXTURE_2D, level, GL_TEXTURE_HEIGHT, height);
    gl->GetTexLevelParameteriv(GL_TEXTURE_2D, level, GL_TEXTURE_INTERNAL_FORMAT, &format);
    if (gl->GetError() != GL_NO_ERROR) return -3;
    return *width > 0 && *height > 0 && format == GL_RGBA8 ? 1 : -1;
}

/* This scope owns just the framebuffer. The caller keeps the texture and
 * the context alive. A nested pass can leave another window current. */
typedef struct {
    xl_gl_context *owner;
    GLuint name;
    GLint draw, read, viewport[4];
} xl_gl_target;

static int restore_target(GladGLContext *gl, xl_gl_target *target)
{
    gl->BindFramebuffer(GL_DRAW_FRAMEBUFFER, (GLuint)target->draw);
    gl->BindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)target->read);
    gl->Viewport(target->viewport[0], target->viewport[1], target->viewport[2], target->viewport[3]);
    if (target->name) gl->DeleteFramebuffers(1, &target->name);
    free(target);
    return gl->GetError() == GL_NO_ERROR;
}

XL_EXPORT int xl_gl_target_begin(void *handle, unsigned int texture, int level,
                                 void **out, int *width, int *height)
{
    if (!out || !width || !height) return -1;
    *out = NULL;
    *width = *height = 0;
    if (!handle || !texture || level < 0 || level > 30) return -1;
    GladGLContext *gl = xl_gl_table(handle);
    if (!gl) return -3;
    if (gl->GetError() != GL_NO_ERROR) return -2;

    GLint bound = 0, w = 0, h = 0, limit[2] = {0};
    gl->GetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
    gl->GetIntegerv(GL_MAX_VIEWPORT_DIMS, limit);
    if (gl->GetError() != GL_NO_ERROR) return -3;
    int status = bind_rgba_level(gl, texture, level, &w, &h);
    gl->BindTexture(GL_TEXTURE_2D, (GLuint)bound);
    if (gl->GetError() != GL_NO_ERROR) return -3;
    if (status != 1) return status;
    if (w > limit[0] || h > limit[1]) return -1;

    xl_gl_target *target = calloc(1, sizeof(*target));
    if (!target) return 0;
    target->owner = handle;
    gl->GetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &target->draw);
    gl->GetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &target->read);
    gl->GetIntegerv(GL_VIEWPORT, target->viewport);
    if (gl->GetError() != GL_NO_ERROR) {
        free(target);
        return -3;
    }
    gl->GenFramebuffers(1, &target->name);
    if (gl->GetError() != GL_NO_ERROR || !target->name) goto failed;
    gl->BindFramebuffer(GL_FRAMEBUFFER, target->name);
    /* Never attach to the prior framebuffer after a failed bind. */
    if (gl->GetError() != GL_NO_ERROR) goto failed;
    gl->FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, level);
    if (gl->GetError() != GL_NO_ERROR) goto failed;
    GLenum state = gl->CheckFramebufferStatus(GL_FRAMEBUFFER);
    if (gl->GetError() != GL_NO_ERROR || state != GL_FRAMEBUFFER_COMPLETE) goto failed;
    gl->Viewport(0, 0, w, h);
    if (gl->GetError() != GL_NO_ERROR) goto failed;
    *width = w;
    *height = h;
    *out = target;
    return 1;

failed:
    restore_target(gl, target);
    return -3;
}

XL_EXPORT int xl_gl_target_end(void *handle)
{
    xl_gl_target *target = handle;
    if (!target) return 0;
    GladGLContext *gl = xl_gl_table(target->owner);
    if (!gl) {
        /* A lost context must release its own GL objects on destruction. */
        free(target);
        return 0;
    }
    GLenum pending = gl->GetError();
    return restore_target(gl, target) && pending == GL_NO_ERROR;
}

/* A whole level reports its dimensions to the caller. A region is checked
 * against the same level, but the byte budget only applies to the result. */
static int texture_pixels(void *handle, GLuint texture, int level, int budget, int top_down,
                          int x, int y, int region_w, int region_h, int *width, int *height, void **pixels)
{
    if (!width || !height || !pixels) return -1;
    *pixels = NULL;
    *width = *height = 0;
    if (!handle || !texture || level < 0 || level > 30 || budget < 4) return -1;
    GladGLContext *gl = xl_gl_table(handle);
    if (!gl) return -3;
    if (gl->GetError() != GL_NO_ERROR) return -2;

    GLint bound = 0, w = 0, h = 0;
    gl->GetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
    if (gl->GetError() != GL_NO_ERROR) return -3;
    int status = bind_rgba_level(gl, texture, level, &w, &h);
    if (status == 1) {
        if (region_w) {
            if (region_w > w || region_h > h || x > w - region_w || y > h - region_h)
                status = -1;
            w = region_w;
            h = region_h;
        }
        if (w > budget / 4 / h) status = -1;
        if (status == 1)
            status = read_rgba_pixels(gl, level, region_w ? texture : 0, x, y, w, h, top_down, pixels);
    }
    gl->BindTexture(GL_TEXTURE_2D, (GLuint)bound);
    if (gl->GetError() != GL_NO_ERROR) {
        free(*pixels);
        *pixels = NULL;
        return -3;
    }
    if (status == 1) {
        *width = w;
        *height = h;
    }
    return status;
}

XL_EXPORT int xl_gl_read_texture_rgba(void *handle, unsigned int texture, int level, int budget, int top_down,
                                       int *width, int *height, void **pixels)
{
    return texture_pixels(handle, texture, level, budget, top_down, 0, 0, 0, 0, width, height, pixels);
}

XL_EXPORT int xl_gl_read_region_rgba(void *handle, unsigned int texture, int level, int x, int y,
                                      int width, int height, int budget, int top_down, void **pixels)
{
    if (!pixels) return -1;
    *pixels = NULL;
    if (x < 0 || y < 0 || width <= 0 || height <= 0 || budget < 4 || width > budget / 4 / height)
        return -1;
    int w, h;
    return texture_pixels(handle, texture, level, budget, top_down, x, y, width, height, &w, &h, pixels);
}

/* Source memory belongs to xlang. Force client-memory unpacking even when
 * the application has a pixel buffer bound. Never change the active unit. */
static int write_rgba_pixels(void *handle, GLuint name, int level, int x, int y,
                             int width, int height, int stride, int top_down,
                             const uint8_t *data, size_t length, unsigned int *created)
{
    if (!handle || !data || width < 1 || height < 1 || width > INT_MAX / 4 / height || stride < 0)
        return -1;
    int row = width * 4;
    if (!stride) stride = row;
    if (stride < row || (size_t)height > SIZE_MAX / (size_t)stride) return -1;
    size_t source_size = (size_t)height * (size_t)stride;
    if (length < source_size - (size_t)(stride - row) || length > source_size) return -1;

    GladGLContext *gl = xl_gl_table(handle);
    if (!gl) return -3;
    if (gl->GetError() != GL_NO_ERROR) return -2;
    GLint limit = 0, bound = 0, buffer = 0, saved[4] = {0};
    const GLenum keys[] = {GL_UNPACK_ALIGNMENT, GL_UNPACK_ROW_LENGTH,
                           GL_UNPACK_SKIP_ROWS, GL_UNPACK_SKIP_PIXELS};
    const GLint tight[] = {1, 0, 0, 0};
    gl->GetIntegerv(GL_MAX_TEXTURE_SIZE, &limit);
    gl->GetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
    gl->GetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING, &buffer);
    for (int i = 0; i < 4; ++i) gl->GetIntegerv(keys[i], &saved[i]);
    if (gl->GetError() != GL_NO_ERROR) return -3;
    if (width > limit || height > limit) return -1;

    uint8_t *staging = NULL;
    if (height > 1 && (top_down || stride != row)) {
        staging = malloc((size_t)row * height);
        if (!staging) return 0;
        for (int y = 0; y < height; ++y) {
            int src = top_down ? height - 1 - y : y;
            memcpy(staging + (size_t)y * row, data + (size_t)src * stride, (size_t)row);
        }
        data = staging;
    }

    if (created) {
        gl->GenTextures(1, &name);
        if (gl->GetError() != GL_NO_ERROR || !name) {
            free(staging);
            if (name) gl->DeleteTextures(1, &name);
            return -3;
        }
        gl->BindTexture(GL_TEXTURE_2D, name);
    } else {
        GLint w = 0, h = 0;
        int status = bind_rgba_level(gl, name, level, &w, &h);
        if (status == 1 && (x > w - width || y > h - height)) status = -1;
        if (status != 1) {
            free(staging);
            gl->BindTexture(GL_TEXTURE_2D, (GLuint)bound);
            return gl->GetError() == GL_NO_ERROR ? status : -3;
        }
    }
    if (buffer) gl->BindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
    for (int i = 0; i < 4; ++i)
        if (saved[i] != tight[i]) gl->PixelStorei(keys[i], tight[i]);
    GLenum error = gl->GetError();
    if (error == GL_NO_ERROR && !created) {
        gl->TexSubImage2D(GL_TEXTURE_2D, level, x, y, width, height, GL_RGBA, GL_UNSIGNED_BYTE, data);
        error = gl->GetError();
    } else if (error == GL_NO_ERROR) {
        gl->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        gl->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        gl->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        gl->TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        gl->TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
        error = gl->GetError();
    }
    free(staging);
    for (int i = 0; i < 4; ++i)
        if (saved[i] != tight[i]) gl->PixelStorei(keys[i], saved[i]);
    if (buffer) gl->BindBuffer(GL_PIXEL_UNPACK_BUFFER, (GLuint)buffer);
    gl->BindTexture(GL_TEXTURE_2D, (GLuint)bound);
    if (gl->GetError() != GL_NO_ERROR || error != GL_NO_ERROR) {
        if (created) gl->DeleteTextures(1, &name);
        return -3;
    }
    if (created) *created = name;
    return 1;
}

XL_EXPORT int xl_gl_texture_rgba(void *handle, int width, int height, int stride, int top_down,
                                 const uint8_t *data, size_t length, unsigned int *texture)
{
    if (!texture) return -1;
    *texture = 0;
    return write_rgba_pixels(handle, 0, 0, 0, 0, width, height, stride, top_down, data, length, texture);
}

XL_EXPORT int xl_gl_update_texture_rgba(void *handle, unsigned int texture, int level, int x, int y,
                                        int width, int height, int stride, int top_down,
                                        const uint8_t *data, size_t length)
{
    if (!texture || level < 0 || level > 30 || x < 0 || y < 0) return -1;
    return write_rgba_pixels(handle, texture, level, x, y, width, height, stride, top_down, data, length, NULL);
}
