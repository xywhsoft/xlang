#include <openvino/c/openvino.h>
#include <cmath>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "xl_openvino.h"

namespace {
constexpr size_t max_values = 16 * 1024 * 1024;

// OpenVINO allocates a separate C handle for every tensor and port lookup.
template<class T, void (*Free)(T *)> struct Owner {
    T *ptr = nullptr;
    Owner() = default;
    Owner(const Owner &) = delete;
    Owner &operator=(const Owner &) = delete;
    ~Owner() { if (ptr) Free(ptr); }
};
using Tensor = Owner<ov_tensor_t, ov_tensor_free>;

struct Port {
    std::string name;
    std::vector<int> shape;
    size_t count = 1;
};

struct Shape {
    ov_shape_t shape{};
    ~Shape() { if (shape.dims) ov_shape_free(&shape); }
};

struct Partial {
    ov_partial_shape_t shape{};
    ~Partial() { if (shape.dims) ov_partial_shape_free(&shape); }
};

bool accepts(ov_dimension_t range, int value) {
    return value >= range.min && (range.max < 0 || value <= range.max);
}

// Read [rank, d0, ..., rank, ...] in input-port order. Keep all dimension
// buffers alive through the single reshape so related inputs change together.
bool specialize(ov_model_t *model, const int *spec, int length) {
    size_t count = 0;
    if (!spec || length <= 0 || ov_model_inputs_size(model, &count) != OK ||
        count == 0 || count > 256) return false;
    std::vector<size_t> indices;
    std::vector<std::vector<ov_dimension_t>> dims(count);
    std::vector<ov_partial_shape_t> shapes;
    size_t total = 0;
    int pos = 0;
    for (size_t i = 0; i < count; ++i) {
        if (pos >= length) return false;
        int rank = spec[pos++];
        if (rank < 0 || rank > 16 || rank > length - pos) return false;
        Owner<ov_output_const_port_t, ov_output_const_port_free> handle;
        Partial declared;
        if (ov_model_const_input_by_index(model, i, &handle.ptr) != OK ||
            ov_port_get_partial_shape(handle.ptr, &declared.shape) != OK ||
            !accepts(declared.shape.rank, rank)) return false;
        // Fixed scalar inputs already have their final shape. Passing an empty
        // dimension vector back to the reshape API can reject a valid scalar.
        const bool fixed_rank = declared.shape.rank.min >= 0 && declared.shape.rank.min == declared.shape.rank.max;
        if (fixed_rank && rank > 0 && !declared.shape.dims) return false;
        bool dynamic = !fixed_rank;
        size_t elements = 1;
        for (int axis = 0; axis < rank; ++axis) {
            int value = spec[pos++];
            if (value < 1 || size_t(value) > max_values / elements) return false;
            if (fixed_rank) {
                const auto range = declared.shape.dims[axis];
                if (!accepts(range, value)) return false;
                dynamic = dynamic || range.min < 0 || range.min != range.max;
            }
            elements *= size_t(value);
            dims[i].push_back({value, value});
        }
        if (elements > max_values - total) return false;
        total += elements;
        if (dynamic) {
            indices.push_back(i);
            shapes.push_back({{rank, rank}, dims[i].data()});
        }
    }
    if (pos != length) return false;
    return shapes.empty() ||
           ov_model_reshape_by_port_indexes(model, indices.data(), shapes.data(), shapes.size()) == OK;
}

// Reject residual dynamic shapes and unsupported precisions before the CPU plugin
// allocates request buffers. An unnamed port remains accessible by index.
bool describe(ov_model_t *model, bool output, std::vector<Port> &ports, size_t &total) {
    size_t n = 0;
    auto size = output ? ov_model_outputs_size : ov_model_inputs_size;
    auto get = output ? ov_model_const_output_by_index : ov_model_const_input_by_index;
    if (size(model, &n) != OK || n == 0 || n > 256) return false;
    ports.resize(n);
    for (size_t i = 0; i < n; ++i) {
        Owner<ov_output_const_port_t, ov_output_const_port_free> handle;
        Shape dims;
        ov_element_type_e type;
        auto &p = ports[i];
        if (get(model, i, &handle.ptr) != OK || ov_port_get_element_type(handle.ptr, &type) != OK ||
            type != F32 || ov_const_port_get_shape(handle.ptr, &dims.shape) != OK ||
            dims.shape.rank < 0 || dims.shape.rank > 16) return false;
        for (int64_t axis = 0; axis < dims.shape.rank; ++axis) {
            const auto d = dims.shape.dims[axis];
            if (d <= 0 || size_t(d) > max_values / p.count) return false;
            p.count *= size_t(d);
            p.shape.push_back(int(d));
        }
        if (p.count > max_values - total) return false;
        total += p.count;
        char *name = nullptr;
        if (ov_port_get_any_name(handle.ptr, &name) == OK && name) {
            std::unique_ptr<const char, decltype(&ov_free)> guard(name, ov_free);
            p.name = name;
        }
    }
    return true;
}

bool data(ov_tensor_t *tensor, size_t count, void **buffer) {
    ov_element_type_e type;
    size_t n = 0;
    return ov_tensor_get_element_type(tensor, &type) == OK && type == F32 &&
           ov_tensor_get_size(tensor, &n) == OK && n == count &&
           ov_tensor_data(tensor, buffer) == OK && *buffer;
}

bool finite_tensor(const float *values, size_t n) {
    for (size_t i = 0; i < n; ++i) if (!std::isfinite(values[i])) return false;
    return true;
}
} // namespace

struct xl_ov_model {
    Owner<ov_core_t, ov_core_free> core;
    Tensor weights;
    Owner<ov_model_t, ov_model_free> graph;
    Owner<ov_compiled_model_t, ov_compiled_model_free> program;
    Owner<ov_infer_request_t, ov_infer_request_free> request;
    std::vector<Port> inputs, outputs;
    size_t count = 0;

    const Port *port(int output, int index) const {
        const auto &ports = output ? outputs : inputs;
        return size_t(index) < ports.size() ? &ports[index] : nullptr;
    }
};

struct xl_ov_result {
    std::vector<std::vector<float>> outputs;
};

xl_ov_model *xl_ov_load(const char *graph, size_t size, const char *weights, size_t length) {
    return xl_ov_load_shaped(nullptr, 0, graph, size, weights, length);
}

xl_ov_model *xl_ov_load_shaped(const int *spec, int spec_length, const char *graph, size_t size,
                               const char *weights, size_t length) {
    try {
        auto m = std::make_unique<xl_ov_model>();
        if (!graph || (length && !weights) || !size || size > 256u * 1024 * 1024 || length > 256u * 1024 * 1024 ||
            ov_core_create(&m->core.ptr) != OK) return nullptr;
        if (length) {
            // IR constants can share the tensor's storage long after this call.
            int64_t n = int64_t(length);
            ov_shape_t shape{1, &n};
            void *buf = nullptr;
            if (ov_tensor_create(U8, shape, &m->weights.ptr) != OK ||
                ov_tensor_data(m->weights.ptr, &buf) != OK || !buf) return nullptr;
            std::memcpy(buf, weights, length);
        }
        size_t out_size = 0;
        if (ov_core_read_model_from_memory_buffer(m->core.ptr, graph, size, m->weights.ptr, &m->graph.ptr) != OK ||
            (spec_length != 0 && !specialize(m->graph.ptr, spec, spec_length)) ||
            !describe(m->graph.ptr, false, m->inputs, m->count) ||
            !describe(m->graph.ptr, true, m->outputs, out_size)) return nullptr;
        if (ov_core_compile_model(m->core.ptr, m->graph.ptr, "CPU", 4, &m->program.ptr,
                                  "INFERENCE_PRECISION_HINT", "f32", "INFERENCE_NUM_THREADS", "1") != OK ||
            ov_compiled_model_create_infer_request(m->program.ptr, &m->request.ptr) != OK) return nullptr;
        return m.release();
    } catch (...) { return nullptr; }
}

void xl_ov_close(xl_ov_model *m) { delete m; }

int xl_ov_ports(xl_ov_model *m, int output) {
    return int(output ? m->outputs.size() : m->inputs.size());
}

int xl_ov_dim(xl_ov_model *m, int output, int index, int axis) {
    const auto *p = m->port(output, index);
    if (!p) return -1;
    if (axis == -2) return int(p->count);
    if (axis == -1) return int(p->shape.size());
    return size_t(axis) < p->shape.size() ? p->shape[axis] : -1;
}

const char *xl_ov_name(xl_ov_model *m, int output, int index) {
    const auto *p = m->port(output, index);
    return p ? p->name.c_str() : "";
}

xl_ov_result *xl_ov_infer_bytes(xl_ov_model *m, const char *values, size_t size) {
    if (size != m->count * sizeof(float)) return nullptr;
    try {
        // Fill every input on every call, including after an earlier failure.
        for (size_t i = 0; i < m->inputs.size(); ++i) {
            Tensor input;
            void *ptr = nullptr;
            const size_t n = m->inputs[i].count;
            if (ov_infer_request_get_input_tensor_by_index(m->request.ptr, i, &input.ptr) != OK ||
                !data(input.ptr, n, &ptr)) return nullptr;
            std::memcpy(ptr, values, n * sizeof(float));
            if (!finite_tensor(static_cast<const float *>(ptr), n)) return nullptr;
            values += n * sizeof(float);
        }
        if (ov_infer_request_infer(m->request.ptr) != OK) return nullptr;
        auto result = std::make_unique<xl_ov_result>();
        for (size_t i = 0; i < m->outputs.size(); ++i) {
            Tensor output;
            void *ptr = nullptr;
            const size_t n = m->outputs[i].count;
            if (ov_infer_request_get_output_tensor_by_index(m->request.ptr, i, &output.ptr) != OK ||
                !data(output.ptr, n, &ptr)) return nullptr;
            const auto *p = static_cast<const float *>(ptr);
            if (!finite_tensor(p, n)) return nullptr;
            result->outputs.emplace_back(p, p + n);
        }
        return result.release();
    } catch (...) { return nullptr; }
}

xl_ov_result *xl_ov_infer(xl_ov_model *m, const float *values, int count) {
    if (size_t(count) != m->count) return nullptr;
    return xl_ov_infer_bytes(m, reinterpret_cast<const char *>(values), m->count * sizeof(float));
}

void xl_ov_release(xl_ov_result *r) { delete r; }
int xl_ov_outputs(xl_ov_result *r) { return int(r->outputs.size()); }

int xl_ov_size(xl_ov_result *r, int port) {
    return size_t(port) < r->outputs.size() ? int(r->outputs[port].size()) : -1;
}

double xl_ov_value(xl_ov_result *r, int port, int index) {
    if (size_t(port) >= r->outputs.size() || size_t(index) >= r->outputs[port].size()) return 0;
    return r->outputs[port][index];
}

xbytesview xl_ov_bytes(xl_ov_result *r, int port) {
    if (size_t(port) >= r->outputs.size()) return {nullptr, 0};
    const auto &values = r->outputs[port];
    return {reinterpret_cast<const unsigned char *>(values.data()), values.size() * sizeof(float)};
}
