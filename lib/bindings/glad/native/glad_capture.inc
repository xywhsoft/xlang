#include <limits.h>

XL_EXPORT void xl_gl_framebuffer_size(void *handle, int *width, int *height)
{
    xl_gl_context *context = handle;
    glfwGetFramebufferSize(context->window, width, height);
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
    size_t stride = (size_t)width * 4;
    unsigned char *dst = calloc((size_t)height, stride);
    if (!dst) return 0;

    GLint fbo = 0, buffer = 0, source = 0;
    const GLenum keys[] = {GL_PACK_ALIGNMENT, GL_PACK_ROW_LENGTH, GL_PACK_SKIP_ROWS,
                           GL_PACK_SKIP_PIXELS, 0x8758 /* GL_PACK_INVERT_MESA */};
    GLint saved[5] = {0};
    const GLint tight[] = {1, 0, 0, 0, 0};
    int count = glfwExtensionSupported("GL_MESA_pack_invert") ? 5 : 4;
    gl->GetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &fbo);
    gl->GetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &buffer);
    for (int i = 0; i < count; ++i) gl->GetIntegerv(keys[i], &saved[i]);
    if (gl->GetError() != GL_NO_ERROR) {
        free(dst);
        return -3;
    }
    if (fbo) gl->BindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    gl->GetIntegerv(GL_READ_BUFFER, &source);
    gl->ReadBuffer(GL_BACK);
    if (buffer) gl->BindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    for (int i = 0; i < count; ++i)
        if (saved[i] != tight[i]) gl->PixelStorei(keys[i], tight[i]);
    GLenum error = gl->GetError();
    if (error == GL_NO_ERROR) {
        gl->ReadPixels(x, y, width, height, GL_RGBA, GL_UNSIGNED_BYTE, dst);
        error = gl->GetError();
    }
    for (int i = 0; i < count; ++i)
        if (saved[i] != tight[i]) gl->PixelStorei(keys[i], saved[i]);
    if (buffer) gl->BindBuffer(GL_PIXEL_PACK_BUFFER, (GLuint)buffer);
    gl->ReadBuffer((GLenum)source);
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

/* Source memory belongs to xlang. Force client-memory unpacking even when
 * the application has a pixel buffer bound. Never change the active unit. */
XL_EXPORT int xl_gl_texture_rgba(void *handle, int width, int height, int stride, int top_down,
                                 const uint8_t *data, size_t length, unsigned int *texture)
{
    if (!texture) return -1;
    *texture = 0;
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

    GLuint name = 0;
    gl->GenTextures(1, &name);
    if (gl->GetError() != GL_NO_ERROR || !name) {
        free(staging);
        if (name) gl->DeleteTextures(1, &name);
        return -3;
    }
    gl->BindTexture(GL_TEXTURE_2D, name);
    if (buffer) gl->BindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
    for (int i = 0; i < 4; ++i)
        if (saved[i] != tight[i]) gl->PixelStorei(keys[i], tight[i]);
    GLenum error = gl->GetError();
    if (error == GL_NO_ERROR) {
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
        gl->DeleteTextures(1, &name);
        return -3;
    }
    *texture = name;
    return 1;
}
