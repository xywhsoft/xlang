#include <zmq.h>
#include <cerrno>
#include <cstring>
#include <deque>
#include <memory>
#include <new>
#include "xl_zeromq.h"

namespace {
constexpr int timeout = -1, over_limit = -2, duplicate_socket = -3;

struct Context {
    void *raw = nullptr;
    ~Context() {
        if (raw) while (zmq_ctx_term(raw) < 0 && zmq_errno() == EINTR) {}
    }
};

struct Frame {
    zmq_msg_t msg;
    Frame() { zmq_msg_init(&msg); }
    ~Frame() { zmq_msg_close(&msg); }
    Frame(const Frame &) = delete;
    Frame &operator=(const Frame &) = delete;
};
}

struct xl_zmq_context {
    std::shared_ptr<Context> owner = std::make_shared<Context>();
};

struct xl_zmq_socket {
    std::shared_ptr<Context> owner;
    void *raw = nullptr;
    char endpoint[2048] = {};
    size_t max_bytes, max_parts;
    std::deque<Frame> frames;

    // Do not allow a later call to continue a broken multipart message.
    void invalidate() {
        if (raw) zmq_close(raw);
        raw = nullptr;
        frames.clear();
    }
    ~xl_zmq_socket() { invalidate(); }
};

const char *xl_zmq_error(int code) {
    if (code == duplicate_socket) return "Duplicate socket in poll";
    if (code == over_limit) return "ZeroMQ message exceeds socket limits";
    return zmq_strerror(code);
}

int xl_zmq_new(int threads, xl_zmq_context **out) {
    *out = nullptr;
    if (threads < 1 || threads > 64) return EINVAL;
    try {
        auto ctx = std::make_unique<xl_zmq_context>();
        ctx->owner->raw = zmq_ctx_new();
        if (!ctx->owner->raw || zmq_ctx_set(ctx->owner->raw, ZMQ_IO_THREADS, threads) < 0)
            return zmq_errno();
        *out = ctx.release();
        return 0;
    } catch (...) { return ENOMEM; }
}

void xl_zmq_release(xl_zmq_context *ctx) { delete ctx; }

int xl_zmq_shutdown(xl_zmq_context *ctx) {
    return zmq_ctx_shutdown(ctx->owner->raw) < 0 ? zmq_errno() : 0;
}

int xl_zmq_open(xl_zmq_context *ctx, int kind, int ms, int max_bytes, int max_parts, xl_zmq_socket **out) {
    *out = nullptr;
    if (kind < ZMQ_PAIR || kind > ZMQ_XSUB || ms < 0 || max_bytes < 1 || max_parts < 1) return EINVAL;
    try {
        auto s = std::make_unique<xl_zmq_socket>();
        s->owner = ctx->owner;
        s->raw = zmq_socket(s->owner->raw, kind);
        if (!s->raw) return zmq_errno();
        s->max_bytes = max_bytes;
        s->max_parts = max_parts;
        auto set = [&](int option, int value) {
            return zmq_setsockopt(s->raw, option, &value, sizeof(value)) == 0;
        };
        if (!set(ZMQ_LINGER, 0) || !set(ZMQ_SNDTIMEO, ms) || !set(ZMQ_RCVTIMEO, ms)
            || (kind == ZMQ_ROUTER && !set(ZMQ_ROUTER_MANDATORY, 1))
            || ((kind == ZMQ_REQ || kind == ZMQ_DEALER || kind == ZMQ_PUSH) && !set(ZMQ_IMMEDIATE, 1)))
            return zmq_errno();
        *out = s.release();
        return 0;
    } catch (...) { return ENOMEM; }
}

void xl_zmq_close(xl_zmq_socket *s) { delete s; }

int xl_zmq_endpoint(xl_zmq_socket *s, int action, const char *address, size_t length) {
    if (!s->raw) return ENOTSOCK;
    if (!address || length == 0 || length >= sizeof(s->endpoint) - 16 || std::strlen(address) != length)
        return EINVAL;
    switch (action) {
        case 0: {
            if (zmq_bind(s->raw, address) < 0) return zmq_errno();
            size_t n = sizeof(s->endpoint);
            return zmq_getsockopt(s->raw, ZMQ_LAST_ENDPOINT, s->endpoint, &n) < 0 ? zmq_errno() : 0;
        }
        case 1: return zmq_connect(s->raw, address) < 0 ? zmq_errno() : 0;
        case 2: return zmq_unbind(s->raw, address) < 0 ? zmq_errno() : 0;
        case 3: return zmq_disconnect(s->raw, address) < 0 ? zmq_errno() : 0;
        default: return EINVAL;
    }
}

const char *xl_zmq_last(xl_zmq_socket *s) { return s->endpoint; }

int xl_zmq_filter(xl_zmq_socket *s, int option, const char *data, size_t length) {
    if (!s->raw) return ENOTSOCK;
    int key;
    switch (option) {
        case 0: key = ZMQ_SUBSCRIBE; break;
        case 1: key = ZMQ_UNSUBSCRIBE; break;
        case 2:
            if (length == 0 || length > 255 || !data[0]) return EINVAL;
            key = ZMQ_ROUTING_ID;
            break;
        default: return EINVAL;
    }
    return zmq_setsockopt(s->raw, key, data ? data : "", length) < 0 ? zmq_errno() : 0;
}

int xl_zmq_linger(xl_zmq_socket *s, int ms) {
    if (!s->raw) return ENOTSOCK;
    if (ms < 0) return EINVAL;
    return zmq_setsockopt(s->raw, ZMQ_LINGER, &ms, sizeof(ms)) < 0 ? zmq_errno() : 0;
}

int xl_zmq_poll(xl_zmq_socket *s, int write, int ms) {
    if (!s->raw) return ENOTSOCK;
    if (ms < 0) return EINVAL;
    const short events = write ? ZMQ_POLLOUT : ZMQ_POLLIN;
    zmq_pollitem_t item = {s->raw, 0, events, 0};
    if (zmq_poll(&item, 1, ms) < 0) return zmq_errno();
    return item.revents & events ? 0 : timeout;
}

// One call owns this set. The xlang socket array keeps all borrowed sockets alive.
struct xl_zmq_pollset {
    zmq_pollitem_t items[64]{};
    int count = 0;
};

xl_zmq_pollset *xl_zmq_pollset_new(void) {
    return new (std::nothrow) xl_zmq_pollset{};
}

void xl_zmq_pollset_free(xl_zmq_pollset *set) {
    delete set;
}

int xl_zmq_pollset_add(xl_zmq_pollset *set, xl_zmq_socket *s, int events) {
    if (!set || !s || events < 1 || events > 3 || set->count >= 64) return EINVAL;
    if (!s->raw) return ENOTSOCK;
    for (int i = 0; i < set->count; ++i) {
        if (set->items[i].socket == s->raw) return duplicate_socket;
    }
    auto &item = set->items[set->count++];
    item.socket = s->raw;
    item.events = ((events & 1) ? ZMQ_POLLIN : 0) | ((events & 2) ? ZMQ_POLLOUT : 0);
    return 0;
}

int xl_zmq_pollset_wait(xl_zmq_pollset *set, int ms) {
    if (!set || !set->count || ms < 0) return EINVAL;
    return zmq_poll(set->items, set->count, ms) < 0 ? zmq_errno() : 0;
}

int xl_zmq_pollset_events(xl_zmq_pollset *set, int index) {
    if (!set || index < 0 || index >= set->count) return 0;
    const auto &item = set->items[index];
    const int ready = item.revents & item.events;
    return ((ready & ZMQ_POLLIN) ? 1 : 0) | ((ready & ZMQ_POLLOUT) ? 2 : 0);
}

int xl_zmq_send(xl_zmq_socket *s, const XlZmqPart *parts, int count) {
    if (!s->raw) return ENOTSOCK;
    if (!parts || count <= 0) return EINVAL;
    if (size_t(count) > s->max_parts) return over_limit;
    size_t remaining = s->max_bytes;
    for (int i = 0; i < count; ++i) {
        if (parts[i].size > remaining) return over_limit;
        remaining -= parts[i].size;
    }
    for (int i = 0; i < count; ++i) {
        const auto &p = parts[i];
        if (zmq_send(s->raw, p.data ? p.data : "", p.size, i + 1 < count ? ZMQ_SNDMORE : 0) < 0) {
            int code = zmq_errno();
            if (i) s->invalidate();
            return !i && code == EAGAIN ? timeout : code;
        }
    }
    return 0;
}

int xl_zmq_receive(xl_zmq_socket *s, int *count) {
    *count = 0;
    if (!s->raw) return ENOTSOCK;
    s->frames.clear();
    bool more = false, oversized = false;
    size_t remaining = s->max_bytes;
    try {
        do {
            // Once a limit is crossed, discard the rest through the last frame.
            s->frames.emplace_back();
            auto &msg = s->frames.back().msg;
            if (zmq_msg_recv(&msg, s->raw, 0) < 0) {
                int code = zmq_errno();
                s->frames.clear();
                if (more) s->invalidate();
                return !more && code == EAGAIN ? timeout : code;
            }
            more = zmq_msg_more(&msg) != 0;
            size_t length = zmq_msg_size(&msg);
            if (oversized || s->frames.size() > s->max_parts || length > remaining) {
                oversized = true;
                s->frames.clear();
            } else {
                remaining -= length;
            }
        } while (more);
    } catch (...) {
        s->invalidate();
        return ENOMEM;
    }
    if (oversized) return over_limit;
    *count = int(s->frames.size());
    return 0;
}

xbytesview xl_zmq_part(xl_zmq_socket *s, int index) {
    if (size_t(index) >= s->frames.size()) return {nullptr, 0};
    auto &msg = s->frames[index].msg;
    return {static_cast<const unsigned char *>(zmq_msg_data(&msg)), zmq_msg_size(&msg)};
}

void xl_zmq_clear(xl_zmq_socket *s) { s->frames.clear(); }
