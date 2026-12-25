// Link the staged desktop bridge, its GLFW library and OpenGL. The program
// opens its own hidden window and leaves the process's original files alone.
#include <GLFW/glfw3.h>
#include <cassert>
#include <cstdio>
#include <cstring>

struct ImGuiContext;
extern "C" {
ImGuiContext *xl_imgui_create();
void xl_imgui_destroy(ImGuiContext *);
int xl_imgui_desktop_open(ImGuiContext *, int, int, const char *, int);
int xl_imgui_desktop_pixel(ImGuiContext *, int, int);
int xl_imgui_desktop_pixels(ImGuiContext *, int, int, int, int, void **);
void xl_imgui_desktop_pixels_free(void *);
}

template<class T>
static T load_gl(const char *name)
{
    auto address = glfwGetProcAddress(name);
    assert(address);
    T fn;
    static_assert(sizeof(fn) == sizeof(address), "unexpected GL function pointer");
    std::memcpy(&fn, &address, sizeof(fn));
    return fn;
}

static void check_state(GLenum key, GLint expected)
{
    GLint value = -1;
    glGetIntegerv(key, &value);
    assert(glGetError() == GL_NO_ERROR && value == expected);
}

static void check_layout()
{
    check_state(GL_READ_BUFFER, GL_FRONT);
    check_state(GL_PACK_ALIGNMENT, 8);
    check_state(GL_PACK_ROW_LENGTH, 73);
    check_state(GL_PACK_SKIP_ROWS, 2);
    check_state(GL_PACK_SKIP_PIXELS, 3);
}

static void check_bound_object(ImGuiContext *ui, const char *gen, const char *bind,
                               const char *release, GLenum target, GLenum binding)
{
    using Gen = void (*)(GLsizei, GLuint *);
    using Bind = void (*)(GLenum, GLuint);
    using Delete = void (*)(GLsizei, const GLuint *);
    auto generate = load_gl<Gen>(gen);
    auto activate = load_gl<Bind>(bind);
    auto remove = load_gl<Delete>(release);
    GLuint name = 0;
    generate(1, &name);
    assert(name);
    activate(target, name);
    check_state(binding, static_cast<GLint>(name));
    void *data = ui;
    assert(xl_imgui_desktop_pixels(ui, 1, 2, 3, 4, &data) == -1 && !data);
    assert(xl_imgui_desktop_pixel(ui, 3, 4) == -1);
    check_state(binding, static_cast<GLint>(name));
    activate(target, 0);
    remove(1, &name);
    check_layout();
}

int main()
{
    auto *ui = xl_imgui_create();
    assert(ui && xl_imgui_desktop_open(ui, 120, 100, "Readback", 0));
    int width = 0, height = 0;
    glfwGetFramebufferSize(glfwGetCurrentContext(), &width, &height);
    assert(width >= 16 && height >= 16);
    glDrawBuffer(GL_BACK);
    glClearColor(0, 1, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glEnable(GL_SCISSOR_TEST);
    glScissor(0, 0, width, 2);
    glClearColor(1, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glDisable(GL_SCISSOR_TEST);
    glReadBuffer(GL_FRONT);
    glPixelStorei(GL_PACK_ALIGNMENT, 8);
    glPixelStorei(GL_PACK_ROW_LENGTH, 73);
    glPixelStorei(GL_PACK_SKIP_ROWS, 2);
    glPixelStorei(GL_PACK_SKIP_PIXELS, 3);
    check_layout();
    assert(xl_imgui_desktop_pixel(ui, 5, height - 2) == 0xff0000);
    check_layout();
    void *snapshot = nullptr;
    assert(xl_imgui_desktop_pixels(ui, 2, height - 5, 3, 5, &snapshot) == 1 && snapshot);
    check_layout();
    check_bound_object(ui, "glGenBuffers", "glBindBuffer", "glDeleteBuffers", 0x88eb, 0x88ed);
    check_bound_object(ui, "glGenFramebuffers", "glBindFramebuffer", "glDeleteFramebuffers", 0x8ca8, 0x8caa);
    assert(xl_imgui_desktop_pixel(ui, 5, height - 3) == 0x00ff00);
    check_layout();
    xl_imgui_destroy(ui);
    auto *p = static_cast<const unsigned char *>(snapshot);
    for (int row = 0; row < 5; ++row) {
        for (int col = 0; col < 3; ++col, p += 4) {
            assert(p[0] == (row >= 3 ? 255 : 0) && p[1] == (row < 3 ? 255 : 0));
            assert(p[2] == 0 && p[3] == 255);
        }
    }
    xl_imgui_desktop_pixels_free(snapshot);
    std::puts("ImGui read buffer, pack state and RGBA rows ok");
}
