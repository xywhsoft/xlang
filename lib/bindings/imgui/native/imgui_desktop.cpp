#include <imgui.h>
#include <backends/imgui_impl_glfw.h>
#include <backends/imgui_impl_opengl3.h>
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

XL_EXPORT int xl_imgui_desktop_pixel(ImGuiContext *context, int x, int y)
{
    if (!select_window(context)) return -1;
    int width, height;
    glfwGetFramebufferSize(window, &width, &height);
    if (x < 0 || y < 0 || x >= width || y >= height) return -1;
    unsigned char pixel[4] = {};
    glReadPixels(x, height - 1 - y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
    if (glGetError() != GL_NO_ERROR) return -1;
    return (pixel[0] << 16) | (pixel[1] << 8) | pixel[2];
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
