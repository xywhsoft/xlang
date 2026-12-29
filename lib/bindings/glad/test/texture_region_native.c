/* Compile against the exact GLAD MX header used for the candidate DLL or SO.
 * Only this local context's table is changed, before any other thread uses it. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <glad/gl.h>
#include "../include/glad_binding_abi.h"

typedef struct xl_gl_context xl_gl_context;
xl_gl_context *xl_gl_create(int width, int height, const char *title, int visible);
void *xl_gl_table(xl_gl_context *context);
void xl_gl_free(void *data);
void xl_gl_destroy(xl_gl_context *context);

static void read_column(xl_gl_context *owner, GLuint texture, const GLuint *frames)
{
    GladGLContext *gl = xl_gl_table(owner);
    void *pixels = NULL;
    GLint value = 0;
    assert(xl_gl_read_region_rgba(owner, texture, 0, 1, 0, 1, 2, 8, 1, &pixels) == 1);
    assert(pixels && !memcmp(pixels, "A123B456", 8));
    xl_gl_free(pixels);
    gl->GetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &value);
    assert((GLuint)value == frames[0]);
    gl->GetIntegerv(GL_READ_BUFFER, &value);
    assert(value == GL_NONE);
    gl->GetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &value);
    assert((GLuint)value == frames[1]);
    gl->GetIntegerv(GL_PACK_SKIP_ROWS, &value);
    assert(value == 4);
    assert(gl->GetError() == GL_NO_ERROR);
}

int main(void)
{
    xl_gl_context *owner = xl_gl_create(32, 32, "GLAD region read paths", 0);
    assert(owner);
    GladGLContext *gl = xl_gl_table(owner);
    assert(gl);
    GLuint texture, frames[2];
    const uint8_t image[] = "xxxx" "A123" "xxxx" "xxxx" "B456" "xxxx";
    assert(xl_gl_texture_rgba(owner, 3, 2, 12, 1, image, sizeof(image) - 1, &texture) == 1);
    gl->GenFramebuffers(2, frames);
    gl->BindFramebuffer(GL_READ_FRAMEBUFFER, frames[0]);
    gl->ReadBuffer(GL_NONE);
    gl->BindFramebuffer(GL_DRAW_FRAMEBUFFER, frames[1]);
    gl->PixelStorei(GL_PACK_SKIP_ROWS, 4);
    assert(gl->GetError() == GL_NO_ERROR);
#if defined(GL_VERSION_4_5) || defined(GL_ARB_get_texture_sub_image)
    PFNGLGETTEXTURESUBIMAGEPROC saved = gl->GetTextureSubImage;
    if (saved) {
        read_column(owner, texture, frames);
        puts("GLAD direct texture region ok");
        gl->GetTextureSubImage = NULL;
    }
#endif
    read_column(owner, texture, frames);
    puts("GLAD framebuffer texture region ok");
#if defined(GL_VERSION_4_5) || defined(GL_ARB_get_texture_sub_image)
    gl->GetTextureSubImage = saved;
#endif
    gl->DeleteFramebuffers(2, frames);
    gl->DeleteTextures(1, &texture);
    assert(gl->GetError() == GL_NO_ERROR);
    xl_gl_destroy(owner);
    return 0;
}
