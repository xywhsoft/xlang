#include <glad/gl.h>
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <stdlib.h>
#include <string.h>

#ifdef XL_SERVICE_BUILD_DLL
#define XL_EXPORT __declspec(dllexport)
#else
#define XL_EXPORT __attribute__((visibility("default")))
#endif

typedef struct {
    GLFWwindow *window;
    GladGLContext gl;
    int version;
} xl_gl_context;

static unsigned int windows;

XL_EXPORT void xl_gl_destroy(xl_gl_context *context)
{
    if (!context) return;
    glfwDestroyWindow(context->window);
    if (--windows == 0) glfwTerminate();
    free(context);
}

XL_EXPORT xl_gl_context *xl_gl_create(int width, int height, const char *title, int visible)
{
    xl_gl_context *context = calloc(1, sizeof(*context));
    if (!context) return NULL;
    if (windows == 0 && !glfwInit()) {
        free(context);
        return NULL;
    }
    glfwDefaultWindowHints();
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_VISIBLE, visible ? GLFW_TRUE : GLFW_FALSE);
    context->window = glfwCreateWindow(width, height, title, NULL, NULL);
    if (!context->window) {
        if (windows == 0) glfwTerminate();
        free(context);
        return NULL;
    }
    ++windows;
    glfwMakeContextCurrent(context->window);
    context->version = gladLoadGLContext(&context->gl, glfwGetProcAddress);
    if (!context->version || !context->gl.VERSION_3_3) {
        xl_gl_destroy(context);
        return NULL;
    }
    return context;
}

static GladGLContext *current(xl_gl_context *context)
{
    if (glfwGetCurrentContext() != context->window) glfwMakeContextCurrent(context->window);
    return &context->gl;
}

XL_EXPORT void xl_gl_current(xl_gl_context *context) { current(context); }
XL_EXPORT int xl_gl_version(xl_gl_context *context) { return context->version; }
XL_EXPORT GLFWglproc xl_gl_procedure(xl_gl_context *context, const char *name)
{
    current(context);
    return glfwGetProcAddress(name);
}

XL_EXPORT const char *xl_gl_renderer(xl_gl_context *context)
{
    const GLubyte *renderer = current(context)->GetString(GL_RENDERER);
    return renderer ? (const char *)renderer : "";
}

XL_EXPORT void xl_gl_clear(xl_gl_context *context, float red, float green, float blue, float alpha)
{
    GladGLContext *gl = current(context);
    gl->ClearColor(red, green, blue, alpha);
    gl->Clear(GL_COLOR_BUFFER_BIT);
}

XL_EXPORT int xl_gl_pixel(xl_gl_context *context, int x, int y)
{
    int width, height;
    glfwGetFramebufferSize(context->window, &width, &height);
    if (x < 0 || y < 0 || x >= width || y >= height) return -1;
    unsigned char pixel[4] = {0};
    current(context)->ReadPixels(x, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
    return (pixel[0] << 16) | (pixel[1] << 8) | pixel[2];
}

XL_EXPORT void xl_gl_swap(xl_gl_context *context)
{
    current(context);
    glfwSwapBuffers(context->window);
}

XL_EXPORT void xl_gl_poll(void) { if (windows) glfwPollEvents(); }
XL_EXPORT int xl_gl_should_close(xl_gl_context *context) { return glfwWindowShouldClose(context->window); }
