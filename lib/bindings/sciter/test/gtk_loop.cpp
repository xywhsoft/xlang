// Linux classic engine. Run under Xvfb with G_DEBUG=fatal-criticals.
#include "../native/sciter_legacy.cpp"
#include <cassert>
#include <cstdio>

thread_local size_t sciter_active_callbacks = 0;

namespace {
struct Pair {
    Window *main;
    Window *peer;
    int step = 0;
};

int close_in_order(void *opaque)
{
    auto &pair = *static_cast<Pair *>(opaque);
    if (++pair.step == 1) {
        assert(run_window(pair.main) == XL_SCITER_BUSY);
        close_window(pair.peer);
        return G_SOURCE_CONTINUE;
    }
    // Closing the peer must not have stopped the main window's loop.
    assert(pair.step == 2 && window_accepts_values(pair.main));
    close_window(pair.main);
    return G_SOURCE_REMOVE;
}

int interrupt(void *)
{
    gtk.quit();
    return G_SOURCE_REMOVE;
}

int host_idle(void *opaque)
{
    auto &pair = *static_cast<Pair *>(opaque);
    if (++pair.step == 1) {
        close_window(pair.peer);
        return G_SOURCE_CONTINUE;
    }
    assert(pair.step == 2);
    gtk.quit();
    return G_SOURCE_REMOVE;
}
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    auto open = [&] {
        auto *window = static_cast<Window *>(open_window(argv[1], 280, 160));
        assert(window && set_html(window, "<html><body>Inventory</body></html>"));
        return window;
    };
    close_window(open());
    Pair pair{open(), open()};
    assert(gtk.idle_add(G_PRIORITY_DEFAULT_IDLE, close_in_order, &pair, nullptr));
    assert(run_window(pair.main) == HV_OK && pair.step == 2);

    Pair host{nullptr, open()};
    assert(gtk.idle_add(G_PRIORITY_DEFAULT_IDLE, interrupt, nullptr, nullptr));
    assert(run_window(host.peer) == HV_OK);
    assert(window_accepts_values(host.peer));
    assert(gtk.idle_add(G_PRIORITY_DEFAULT_IDLE, host_idle, &host, nullptr));
    gtk.run();
    assert(host.step == 2);
    std::puts("Sciter GTK helper, loop owner and host interruption ok");
}
