#include <ggml.h>
#include <ggml-cpu.h>
#include <gguf.h>
#include <cmath>
#include <cstring>
#include <memory>
#include <vector>

#include "xl_ggml.h"

namespace {
constexpr int invalid = -1, full = -2, failed = -3, bad_model = -4, nonfinite = -5;
constexpr int max_values = 16 * 1024 * 1024;
constexpr size_t max_nodes = 512;

bool shape(int64_t rows, int64_t cols) {
    return rows > 0 && cols > 0 && cols <= max_values && rows <= max_values / cols;
}

bool valid(const float *data, int count) {
    for (int i = 0; i < count; ++i) if (!std::isfinite(data[i])) return false;
    return true;
}
} // namespace

struct xl_ggml_graph {
    ggml_context *ctx = nullptr;
    ggml_cgraph *plan = nullptr;
    int threads = 1;
    ggml_tensor *tensors[max_nodes]{};
    size_t count = 0;
    std::vector<uint8_t> work;

    ~xl_ggml_graph() { if (ctx) ggml_free(ctx); }

    ggml_tensor *get(int id) const {
        return id >= 0 && size_t(id) < count ? tensors[id] : nullptr;
    }

    // Each public operation uses at most three native nodes. Account for
    // alignment and metadata before calling ggml's fixed-size arena allocator.
    bool room(size_t elements) const {
        const size_t need = elements * sizeof(float) + 4 * ggml_tensor_overhead() + 1024;
        return count < max_nodes && need <= ggml_get_mem_size(ctx) - ggml_used_mem(ctx);
    }

    int keep(ggml_tensor *tensor) {
        if (!tensor) return failed;
        tensors[count] = tensor;
        return int(count++);
    }
};

int xl_ggml_create(int memory_mib, int threads, xl_ggml_graph **result) {
    *result = nullptr;
    if (memory_mib < 1 || memory_mib > 512 || threads < 1 || threads > 32) return invalid;
    try {
        ggml_cpu_init();
        auto g = std::make_unique<xl_ggml_graph>();
        g->threads = threads;
        const size_t bytes = size_t(memory_mib) << 20;
        if (bytes < ggml_graph_overhead_custom(max_nodes * 4, false) + 4096) return full;
        g->ctx = ggml_init({bytes, nullptr, false});
        if (!g->ctx) return failed;
        g->plan = ggml_new_graph_custom(g->ctx, max_nodes * 4, false);
        *result = g.release();
        return 0;
    } catch (...) { return failed; }
}

void xl_ggml_free(xl_ggml_graph *g) { delete g; }
int xl_ggml_used(xl_ggml_graph *g) { return int(ggml_used_mem(g->ctx)); }

int xl_ggml_input(xl_ggml_graph *g, int rows, int cols, const float *data, int count) {
    if (!shape(rows, cols) || rows * cols != count) return invalid;
    if (!g->room(count)) return full;
    if (!valid(data, count)) return nonfinite;
    auto *t = ggml_new_tensor_2d(g->ctx, GGML_TYPE_F32, cols, rows);
    std::memcpy(t->data, data, ggml_nbytes(t));
    return g->keep(t);
}

int xl_ggml_load(xl_ggml_graph *g, const char *data, size_t length, const char *name) {
    if (length < 24 || length > (128u << 20) || std::memcmp(data, "GGUF", 4) != 0) return bad_model;
    try {
        // Inspect metadata first. Copy only the requested weight into our arena.
        std::unique_ptr<gguf_context, decltype(&gguf_free)> file(
            gguf_init_from_buffer(data, length, {true, nullptr}), gguf_free);
        if (!file) return bad_model;
        const auto *f = file.get();
        const auto id = gguf_find_tensor(f, name);
        if (id < 0) return bad_model;
        const auto *dims = gguf_get_tensor_ne(f, id);
        const auto type = gguf_get_tensor_type(f, id);
        if (dims[2] != 1 || dims[3] != 1 || !shape(dims[1], dims[0])) return bad_model;
        if (type != GGML_TYPE_F32 && type != GGML_TYPE_F16) return bad_model;
        const int count = int(dims[0] * dims[1]);
        if (!g->room(count)) return full;
        const size_t base = gguf_get_data_offset(f), offset = gguf_get_tensor_offset(f, id);
        const size_t bytes = gguf_get_tensor_size(f, id);
        if (base > length || offset > length - base || bytes > length - base - offset ||
            bytes != count * ggml_type_size(type)) return bad_model;
        std::vector<float> values(count);
        if (type == GGML_TYPE_F32) {
            std::memcpy(values.data(), data + base + offset, bytes);
        } else {
            std::vector<ggml_fp16_t> half(count);
            std::memcpy(half.data(), data + base + offset, bytes);
            ggml_fp16_to_fp32_row(half.data(), values.data(), count);
        }
        return xl_ggml_input(g, int(dims[1]), int(dims[0]), values.data(), count);
    } catch (...) { return failed; }
}

int xl_ggml_set(xl_ggml_graph *g, int id, const float *data, int count) {
    auto *t = g->get(id);
    if (!t || t->op != GGML_OP_NONE || ggml_nelements(t) != count) return invalid;
    if (!valid(data, count)) return nonfinite;
    std::memcpy(t->data, data, ggml_nbytes(t));
    return 0;
}

int xl_ggml_rows(xl_ggml_graph *g, int id) { return int(g->get(id)->ne[1]); }
int xl_ggml_cols(xl_ggml_graph *g, int id) { return int(g->get(id)->ne[0]); }

int xl_ggml_unary(xl_ggml_graph *g, int id, int op, int rows, int cols, double eps) {
    auto *x = g->get(id);
    if (!x) return invalid;
    if (!g->room(op == 7 ? 0 : ggml_nelements(x))) return full;
    auto *ctx = g->ctx;
    switch (op) {
    case 3: return g->keep(ggml_relu(ctx, x));
    case 4: return g->keep(ggml_gelu(ctx, x));
    case 5: return g->keep(ggml_soft_max(ctx, x));
    case 6: return g->keep(ggml_cont(ctx, ggml_transpose(ctx, x)));
    case 7:
        if (!shape(rows, cols) || rows * cols != ggml_nelements(x)) return invalid;
        return g->keep(ggml_reshape_2d(ctx, x, cols, rows));
    case 8:
        if (!(eps >= 1e-30 && eps <= 1e30)) return invalid;
        return g->keep(ggml_norm(ctx, x, float(eps)));
    default: return invalid;
    }
}

int xl_ggml_binary(xl_ggml_graph *g, int id, xl_ggml_graph *other, int rhs, int op) {
    if (g != other) return invalid;
    auto *x = g->get(id), *y = g->get(rhs);
    if (!x || !y) return invalid;
    auto *ctx = g->ctx;
    if (op == 0 || op == 1) {
        if (x->ne[0] != y->ne[0] || (y->ne[1] != x->ne[1] && y->ne[1] != 1)) return invalid;
        if (!g->room(ggml_nelements(x))) return full;
        return g->keep(op == 0 ? ggml_add(ctx, x, y) : ggml_mul(ctx, x, y));
    }
    // ggml_mul_mat(W, X) uses the rows of W as output features.
    // linear uses W directly and ordinary matrix multiplication needs Y transposed.
    if (op != 2 && op != 9) return invalid;
    const auto inner = op == 2 ? y->ne[1] : y->ne[0];
    const auto cols = op == 2 ? y->ne[0] : y->ne[1];
    if (x->ne[0] != inner || !shape(x->ne[1], cols)) return invalid;
    if (!g->room(x->ne[1] * cols + (op == 2 ? ggml_nelements(y) : 0))) return full;
    auto *weights = op == 2 ? ggml_cont(ctx, ggml_transpose(ctx, y)) : y;
    return g->keep(ggml_mul_mat(ctx, weights, x));
}

int xl_ggml_compute(xl_ggml_graph *g, int id) {
    auto *out = g->get(id);
    if (!out) return invalid;
    if (out->op == GGML_OP_NONE) return 0;
    try {
        ggml_graph_clear(g->plan);
        ggml_build_forward_expand(g->plan, out);
        auto plan = ggml_graph_plan(g->plan, g->threads, nullptr);
        if (plan.work_size > ggml_get_mem_size(g->ctx)) return full;
        g->work.resize(plan.work_size);
        plan.work_data = g->work.data();
        if (ggml_graph_compute(g->plan, &plan) != GGML_STATUS_SUCCESS) return failed;
        return valid(ggml_get_data_f32(out), int(ggml_nelements(out))) ? 0 : nonfinite;
    } catch (...) { return failed; }
}

double xl_ggml_value(xl_ggml_graph *g, int id, int index) {
    return ggml_get_data_f32(g->get(id))[index];
}

xbytesview xl_ggml_bytes(xl_ggml_graph *g, int id) {
    auto *t = g->get(id);
    return {static_cast<const unsigned char *>(t->data), ggml_nbytes(t)};
}
