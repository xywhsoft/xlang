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
