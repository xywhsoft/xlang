#include <imgui.h>
#include <backends/imgui_impl_glfw.h>
#include <backends/imgui_impl_opengl3.h>
#include <algorithm>
#include <cstdlib>
#include <cstdint>
#include <new>
#include <GLFW/glfw3.h>

#ifdef XL_SERVICE_BUILD_DLL
#define XL_EXPORT extern "C" __declspec(dllexport)
#else
#define XL_EXPORT extern "C" __attribute__((visibility("default")))
#endif

// The GLFW backend routes installed callbacks through the current ImGui
// context. Keep one platform owner, independent of any CPU-only contexts.
static ImGuiContext *owner;
static GLFWwindow *window;

static bool select_window(ImGuiContext *context)
{
    if (!context || owner != context) return false;
    ImGui::SetCurrentContext(owner);
    glfwMakeContextCurrent(window);
    return glfwGetCurrentContext() == window;
}

// ImDrawCmd stores the GL name until the backend consumes the frame. Closing
// the xlang image revokes its handle immediately but must keep the texture
// alive for already queued commands. Active handles outlive a window safely.
struct DesktopRgba {
    GLuint name;
    int width, height;
    bool retired;
    DesktopRgba *next;
};
static DesktopRgba *images;

static void release_images(bool shutting_down)
{
    DesktopRgba **link = &images;
    while (*link) {
        DesktopRgba *image = *link;
        if (!shutting_down && !image->retired) {
            link = &image->next;
            continue;
        }
        *link = image->next;
        glDeleteTextures(1, &image->name);
        image->name = 0;
        image->next = nullptr;
        if (image->retired) delete image;
    }
}

static bool upload_rgba(GLuint name, int width, int height, const char *pixels, size_t size)
{
    if (!pixels || width <= 0 || height <= 0 ||
        static_cast<size_t>(width) > SIZE_MAX / 4 / static_cast<size_t>(height) ||
        size != static_cast<size_t>(width) * height * 4) return false;
    GLint limit = 0, binding, alignment, row, skip_x, skip_y, buffer = 0;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &limit);
    glGetIntegerv(0x88EF /* GL_PIXEL_UNPACK_BUFFER_BINDING */, &buffer);
    if (buffer || width > limit || height > limit) return false;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &binding);
    glGetIntegerv(GL_UNPACK_ALIGNMENT, &alignment);
    glGetIntegerv(GL_UNPACK_ROW_LENGTH, &row);
    glGetIntegerv(GL_UNPACK_SKIP_PIXELS, &skip_x);
    glGetIntegerv(GL_UNPACK_SKIP_ROWS, &skip_y);
    if (glGetError() != GL_NO_ERROR) return false;

    glBindTexture(GL_TEXTURE_2D, name);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
    glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, 0x812F /* GL_CLAMP_TO_EDGE */);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, 0x812F);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(binding));
    glPixelStorei(GL_UNPACK_ALIGNMENT, alignment);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, row);
    glPixelStorei(GL_UNPACK_SKIP_PIXELS, skip_x);
    glPixelStorei(GL_UNPACK_SKIP_ROWS, skip_y);
    return glGetError() == GL_NO_ERROR;
}

XL_EXPORT void *xl_imgui_desktop_rgba(ImGuiContext *context, int width, int height,
                                      const char *pixels, size_t size)
{
    if (!select_window(context)) return nullptr;
    release_images(false); // uploads are only allowed between frames
    auto *image = new (std::nothrow) DesktopRgba{0, width, height, false, images};
    if (!image) return nullptr;
    glGenTextures(1, &image->name);
    if (!image->name || !upload_rgba(image->name, width, height, pixels, size)) {
        if (image->name) glDeleteTextures(1, &image->name);
        delete image;
        return nullptr;
    }
    images = image;
    return image;
}

XL_EXPORT int xl_imgui_desktop_replace(ImGuiContext *context, void *handle, const char *pixels, size_t size)
{
    auto *image = static_cast<DesktopRgba *>(handle);
    return image && image->name && !image->retired && select_window(context) &&
           upload_rgba(image->name, image->width, image->height, pixels, size);
}

XL_EXPORT void xl_imgui_desktop_retire(void *handle)
{
    auto *image = static_cast<DesktopRgba *>(handle);
    if (!image) return;
    if (image->name) image->retired = true;
    else delete image;
}

XL_EXPORT int xl_imgui_desktop_image(ImGuiContext *context, void *handle,
                                     float width, float height, const char *label)
{
    auto *image = static_cast<DesktopRgba *>(handle);
    if (!image || !image->name || image->retired || !select_window(context)) return -1;
    ImTextureRef texture(static_cast<ImTextureID>(image->name));
    if (label && *label) return ImGui::ImageButton(label, texture, ImVec2(width, height));
    ImGui::Image(texture, ImVec2(width, height));
    return 0;
}

XL_EXPORT int xl_imgui_desktop_overlay(ImGuiContext *context, void *handle, float x, float y,
                                       float width, float height)
{
    auto *image = static_cast<DesktopRgba *>(handle);
    if (!image || !image->name || image->retired || !select_window(context)) return 0;
    ImGui::GetForegroundDrawList()->AddImage(ImTextureRef(static_cast<ImTextureID>(image->name)),
                                             ImVec2(x, y), ImVec2(x + width, y + height));
    return 1;
}

// A region borrows the same GL name as the full image. Keep coordinates
// in texels until submission and allow reversed endpoints for either flip.
XL_EXPORT int xl_imgui_desktop_region(ImGuiContext *context, void *handle,
                                      int left, int top, int right, int bottom,
                                      float x, float y, float width, float height,
                                      unsigned int tint, unsigned int background,
                                      float rounding, int mode, const char *label)
{
    auto *image = static_cast<DesktopRgba *>(handle);
    if (!image || !image->name || image->retired || !select_window(context)) return -1;
    if (left < 0 || left > image->width || right < 0 || right > image->width ||
        top < 0 || top > image->height || bottom < 0 || bottom > image->height ||
        left == right || top == bottom) return -1;
    const ImTextureRef texture(static_cast<ImTextureID>(image->name));
    const ImVec2 uv0(static_cast<float>(left) / image->width, static_cast<float>(top) / image->height);
    const ImVec2 uv1(static_cast<float>(right) / image->width, static_cast<float>(bottom) / image->height);
    if (mode == 2) {
        auto *list = ImGui::GetForegroundDrawList();
        const ImVec2 from(x, y), to(x + width, y + height);
        if (rounding > 0)
            list->AddImageRounded(texture, from, to, uv0, uv1, tint, rounding);
        else
            list->AddImage(texture, from, to, uv0, uv1, tint);
        return 0;
    }
    const ImVec2 size(width, height);
    const ImVec4 bg = ImGui::ColorConvertU32ToFloat4(background);
    const ImVec4 color = ImGui::ColorConvertU32ToFloat4(tint);
    if (mode == 1 && label && *label)
        return ImGui::ImageButton(label, texture, size, uv0, uv1, bg, color);
    if (mode != 0) return -1;
    ImGui::ImageWithBg(texture, size, uv0, uv1, bg, color);
    return 0;
}

XL_EXPORT int xl_imgui_desktop_open(ImGuiContext *context, int width, int height,
                                   const char *title, int visible)
{
    if (!context || owner || !glfwInit()) return 0;
    ImGuiContext *previous = ImGui::GetCurrentContext();
    ImGui::SetCurrentContext(context);
    glfwDefaultWindowHints();
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_VISIBLE, visible ? GLFW_TRUE : GLFW_FALSE);
    window = glfwCreateWindow(width, height, title, nullptr, nullptr);
    if (window) {
        glfwMakeContextCurrent(window);
        if (glfwGetCurrentContext() == window && ImGui_ImplGlfw_InitForOpenGL(window, true)) {
            if (ImGui_ImplOpenGL3_Init("#version 330 core")) {
                owner = context;
                glfwSwapInterval(visible ? 1 : 0);
                return 1;
            }
            ImGui_ImplGlfw_Shutdown();
        }
        glfwDestroyWindow(window);
        window = nullptr;
    }
    glfwTerminate();
    ImGui::SetCurrentContext(previous);
    return 0;
}

extern "C" void xl_imgui_desktop_shutdown(ImGuiContext *context)
{
    if (!context || owner != context) return;
    ImGuiContext *previous = ImGui::GetCurrentContext();
    ImGui::SetCurrentContext(context);
    glfwMakeContextCurrent(window);
    release_images(true);
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    glfwDestroyWindow(window);
    window = nullptr;
    owner = nullptr;
    glfwTerminate();
    ImGui::SetCurrentContext(previous);
}

XL_EXPORT int xl_imgui_desktop_frame(ImGuiContext *context)
{
    if (!select_window(context)) return -1;
    release_images(false);
    glfwPollEvents();
    if (glfwWindowShouldClose(window)) return 0;
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
    return 1;
}

XL_EXPORT int xl_imgui_desktop_draw(ImGuiContext *context, float r, float g, float b)
{
    if (!select_window(context)) return 0;
    int width, height;
    glfwGetFramebufferSize(window, &width, &height);
    glViewport(0, 0, width, height);
    glClearColor(r, g, b, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    return glGetError() == GL_NO_ERROR;
}

// Keep window coordinates separate from OpenGL's lower-left row index.
static bool desktop_rect(ImGuiContext *context, int x, int y, int width, int height, int &bottom)
{
    if (!select_window(context)) return false;
    int fw = 0, fh = 0;
    glfwGetFramebufferSize(window, &fw, &fh);
    if (x < 0 || y < 0 || width < 1 || height < 1 || width > fw || height > fh ||
        x > fw - width || y > fh - height || width > (1 << 24) / height) return false;
    bottom = fh - y - height;
    return true;
}

// Do not interpret a host pointer as a PBO offset. Only read the window's
// back buffer. Restore the caller's read buffer, row layout and skip state.
static bool read_desktop(int x, int bottom, int width, int height, unsigned char *data)
{
    GLint pack = 0, framebuffer = 0, source = 0, alignment = 0, stride = 0, skip_x = 0, skip_y = 0;
    glGetIntegerv(0x88ED /* GL_PIXEL_PACK_BUFFER_BINDING */, &pack);
    glGetIntegerv(0x8CAA /* GL_READ_FRAMEBUFFER_BINDING */, &framebuffer);
    glGetIntegerv(GL_READ_BUFFER, &source);
    glGetIntegerv(GL_PACK_ALIGNMENT, &alignment);
    glGetIntegerv(GL_PACK_ROW_LENGTH, &stride);
    glGetIntegerv(GL_PACK_SKIP_PIXELS, &skip_x);
    glGetIntegerv(GL_PACK_SKIP_ROWS, &skip_y);
    if (glGetError() != GL_NO_ERROR || pack || framebuffer) return false;

    glReadBuffer(GL_BACK);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glPixelStorei(GL_PACK_ROW_LENGTH, 0);
    glPixelStorei(GL_PACK_SKIP_PIXELS, 0);
    glPixelStorei(GL_PACK_SKIP_ROWS, 0);
    const bool ready = glGetError() == GL_NO_ERROR;
    if (ready) glReadPixels(x, bottom, width, height, GL_RGBA, GL_UNSIGNED_BYTE, data);
    glReadBuffer(static_cast<GLenum>(source));
    glPixelStorei(GL_PACK_ALIGNMENT, alignment);
    glPixelStorei(GL_PACK_ROW_LENGTH, stride);
    glPixelStorei(GL_PACK_SKIP_PIXELS, skip_x);
    glPixelStorei(GL_PACK_SKIP_ROWS, skip_y);
    return glGetError() == GL_NO_ERROR && ready;
}

XL_EXPORT int xl_imgui_desktop_pixel(ImGuiContext *context, int x, int y)
{
    int bottom;
    unsigned char pixel[4] = {};
    if (!desktop_rect(context, x, y, 1, 1, bottom) || !read_desktop(x, bottom, 1, 1, pixel)) return -1;
    return (pixel[0] << 16) | (pixel[1] << 8) | pixel[2];
}

XL_EXPORT int xl_imgui_desktop_pixels(ImGuiContext *context, int x, int y,
                                      int width, int height, void **output)
{
    if (!output) return -1;
    *output = nullptr;
    int bottom;
    if (!desktop_rect(context, x, y, width, height, bottom)) return 0;
    const size_t row = static_cast<size_t>(width) * 4;
    auto *data = static_cast<unsigned char *>(std::malloc(row * height));
    if (!data) return -1;
    if (!read_desktop(x, bottom, width, height, data)) {
        std::free(data);
        return -1;
    }
    // OpenGL returns the lowest row first. DesktopImage uses a top-left origin.
    for (int i = 0; i < height / 2; ++i) {
        unsigned char *top = data + i * row;
        std::swap_ranges(top, top + row, data + (height - 1 - i) * row);
    }
    *output = data;
    return 1;
}

XL_EXPORT void xl_imgui_desktop_pixels_free(void *data)
{
    std::free(data);
}

XL_EXPORT int xl_imgui_desktop_swap(ImGuiContext *context)
{
    if (!select_window(context)) return 0;
    glfwSwapBuffers(window);
    return 1;
}

XL_EXPORT void xl_imgui_desktop_request_close(ImGuiContext *context)
{
    if (select_window(context)) glfwSetWindowShouldClose(window, GLFW_TRUE);
}
