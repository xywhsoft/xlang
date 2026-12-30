// Linux, GTK 3, classic engine. Run inside Xvfb with G_DEBUG=fatal-criticals.
#include "../native/sciter_legacy.cpp"
#include <cassert>
#include <cstdio>

thread_local size_t sciter_active_callbacks = 0;

namespace {
void observe_destroy(GtkWidget *, gpointer data)
{
    ++*static_cast<int *>(data);
}

void exercise(const char *path, bool host_first, bool keep_ref)
{
    auto *window = static_cast<Window *>(open_gtk_widget(path, 330, 90));
    assert(window && window->embedded);
    auto *child = static_cast<GtkWidget *>(gtk_handle(window));
    assert(child && !gtk_widget_get_parent(child) && !g_object_is_floating(child));
    int destroyed = 0;
    g_signal_connect(child, "destroy", G_CALLBACK(observe_destroy), &destroyed);
    if (keep_ref) g_object_ref(child);
    auto *host = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    auto *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    auto *sibling = gtk_label_new("Adjacent panel");
    // A parent alone is insufficient. The root must be a GtkWindow.
    gtk_container_add(GTK_CONTAINER(box), child);
    assert(!has_document_host(window) && !attach_gtk_preview(window));
    assert(!set_html(window, "<html/>"));
    assert(window_load_html(window, "<html/>", 7, nullptr, 0, false) == XL_SCITER_BUSY);
    assert(window_load_file(window, "missing.htm", 11) == XL_SCITER_BUSY);
    gtk_container_remove(GTK_CONTAINER(box), child);
    gtk_container_add(GTK_CONTAINER(host), box);
    gtk_container_add(GTK_CONTAINER(box), sibling);
    gtk_container_add(GTK_CONTAINER(box), child);
    gtk_container_remove(GTK_CONTAINER(box), child);
    assert(gtk_handle(window) == child && destroyed == 0);
    gtk_container_add(GTK_CONTAINER(box), child);
    assert(gtk_widget_get_toplevel(child) == host);
    assert(has_document_host(window) && !attach_gtk_preview(window));
    show_window(window);
    assert(gtk_widget_get_visible(child) && !gtk_widget_get_visible(host));
    assert(!gtk_widget_get_visible(sibling) && run_window(window) == XL_SCITER_BUSY);
    gtk_widget_show_all(host);
    assert(set_html(window, "<html><body>Restock A17</body></html>"));
    void *root = nullptr;
    assert(dom_operations.root(window, &root) == SCDOM_OK && root);
    if (host_first) {
        gtk_widget_destroy(host);
        assert(!gtk_handle(window) && !window_accepts_values(window));
        assert(!set_html(window, "<html/>") && run_window(window) == XL_SCITER_CLOSED);
        close_window(window);
    } else {
        close_window(window);
        assert(gtk_widget_get_visible(host) && gtk_widget_get_parent(sibling) == box);
        gtk_widget_destroy(host);
    }
    assert(destroyed == 1);
    unsigned count = 0;
    assert(dom_operations.element_count(root, &count) == XL_SCITER_CLOSED);
    dom_operations.close(root);
    if (keep_ref) g_object_unref(child);
}

struct Session {
    const char *path;
    unsigned step = 0;
};

gboolean advance(gpointer opaque)
{
    auto &session = *static_cast<Session *>(opaque);
    if (session.step < 4) {
        exercise(session.path, session.step & 1, session.step & 2);
        ++session.step;
        return G_SOURCE_CONTINUE;
    }
    gtk_main_quit();
    return G_SOURCE_REMOVE;
}
}

int main(int argc, char **argv)
{
    assert(argc == 2 && legacy_gtk());
    auto *bare = static_cast<Window *>(open_gtk_widget(argv[1], 220, 80));
    assert(bare && gtk_handle(bare));
    assert(!has_document_host(bare) && !set_html(bare, "<html/>"));
    close_window(bare);
    // Do not show the host or iterate the GTK event loop before closing.
    for (int i = 0; i < 4; ++i) {
        auto *preview = static_cast<Window *>(open_gtk_widget(argv[1], 220, 80));
        assert(preview && attach_gtk_preview(preview) && !attach_gtk_preview(preview));
        auto *top = gtk_widget_get_toplevel(static_cast<GtkWidget *>(gtk_handle(preview)));
        assert(GTK_IS_WINDOW(top) && !gtk_widget_get_visible(top));
        int destroyed = 0;
        g_signal_connect(top, "destroy", G_CALLBACK(observe_destroy), &destroyed);
        constexpr char html[] = "<html><body>Preview</body></html>";
        if (i < 2) {
            assert(set_html(preview, html));
        } else {
            assert(window_load_html(preview, html, sizeof(html) - 1, nullptr, 0, false) == HV_OK);
        }
        assert(!gtk_widget_get_visible(top));
        if (i & 1) gtk_widget_destroy(top);
        close_window(preview);
        assert(destroyed == 1);
    }
    Session session{argv[1]};
    assert(g_idle_add(advance, &session));
    gtk_main();
    assert(session.step == 4);
    std::puts("Sciter GTK child, host, retained references and loop ok");
}
