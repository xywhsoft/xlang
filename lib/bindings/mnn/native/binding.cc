#include <MNN/Interpreter.hpp>
#include <MNN/Tensor.hpp>
#include "MNN_generated.h"
#include <cmath>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "xl_mnn.h"

namespace {
constexpr size_t max_values = 16 * 1024 * 1024;

// Check the serialized input declarations before MNN can resolve a dynamic
// batch dimension to one. Only embedded, fixed-size float32 inputs are accepted.
bool valid_graph(const char *bytes, size_t size) {
    if (!bytes || size < 8 || size > 256u * 1024 * 1024) return false;
    flatbuffers::Verifier verifier(reinterpret_cast<const uint8_t *>(bytes), size);
    if (!MNN::VerifyNetBuffer(verifier)) return false;
    const auto *net = MNN::GetNet(bytes);
    const auto *names = net->tensorName();
    const auto *ops = net->oplists();
    if (!names || !names->size() || !ops || !ops->size()) return false;
    size_t count = 0, total = 0;
    for (const auto *op : *ops) {
        if (!op || !op->outputIndexes() || (op->externalPath() && op->externalPath()->size())) return false;
        for (int id : *op->outputIndexes()) if (size_t(id) >= names->size()) return false;
        if (op->inputIndexes()) {
            for (int id : *op->inputIndexes()) if (id < -1 || id >= int(names->size())) return false;
        }
        if (op->type() != MNN::OpType_Input) continue;
        const auto *input = op->main_as_Input();
        if (!input || input->dtype() != MNN::DataType_DT_FLOAT || !input->dims() ||
            input->dims()->size() > 8 || ++count > 256) return false;
        size_t n = 1;
        for (int d : *input->dims()) {
            if (d <= 0 || size_t(d) > max_values / n) return false;
            n *= size_t(d);
        }
        if (n > max_values - total) return false;
        total += n;
    }
    return count != 0;
}

using Tensor = MNN::Tensor;

struct Port {
    std::string name;
    std::vector<int> shape;
    size_t count = 1;
    std::vector<int> device_shape;
    Tensor *device = nullptr; // Owned by the session.
    std::unique_ptr<Tensor> host;
};

bool describe(const std::map<std::string, Tensor *> &tensors, std::vector<Port> &ports, size_t &total) {
    if (tensors.empty() || tensors.size() > 256) return false;
    for (const auto &[name, device] : tensors) {
        if (!device || name.find('\0') != std::string::npos) return false;
        const auto type = device->getType();
        if (type.code != halide_type_float || type.bits != 32 || type.lanes != 1) return false;
        Port p;
        p.name = name;
        p.device = device;
        p.device_shape = device->shape();
        for (int d : p.device_shape) {
            if (d <= 0 || size_t(d) > max_values / p.count) return false;
            p.count *= size_t(d);
        }
        if (p.count > max_values - total) return false;
        total += p.count;
        // CAFFE is dense and channel-first even when the device uses NHWC or NC4HW4.
        p.host = std::make_unique<Tensor>(device, Tensor::CAFFE, true);
        if (!p.host->host<float>() || size_t(p.host->elementSize()) != p.count) return false;
        p.shape = p.host->shape();
        ports.emplace_back(std::move(p));
    }
    return true;
}

bool finite_tensor(const float *values, size_t n) {
    for (size_t i = 0; i < n; ++i) if (!std::isfinite(values[i])) return false;
    return true;
}
} // namespace

struct xl_mnn_model {
    std::unique_ptr<MNN::Interpreter, decltype(&MNN::Interpreter::destroy)> net{nullptr, MNN::Interpreter::destroy};
    MNN::Session *session = nullptr; // Released by the interpreter.
    std::vector<Port> inputs, outputs;
    size_t count = 0;

    const Port *port(int output, int index) const {
        const auto &ports = output ? outputs : inputs;
        return size_t(index) < ports.size() ? &ports[index] : nullptr;
    }
};

struct xl_mnn_result {
    std::vector<std::vector<float>> outputs;
};

xl_mnn_model *xl_mnn_load(const char *graph, size_t size) {
    try {
        if (!valid_graph(graph, size)) return nullptr;
        auto m = std::make_unique<xl_mnn_model>();
        m->net.reset(MNN::Interpreter::createFromBuffer(graph, size));
        if (!m->net) return nullptr;
        MNN::ScheduleConfig config;
        config.type = MNN_FORWARD_CPU;
        config.numThread = 1;
        m->session = m->net->createSession(config);
        if (!m->session) return nullptr;
        size_t outputs = 0;
        if (!describe(m->net->getSessionInputAll(m->session), m->inputs, m->count) ||
            !describe(m->net->getSessionOutputAll(m->session), m->outputs, outputs)) return nullptr;
        return m.release();
    } catch (...) { return nullptr; }
}

void xl_mnn_close(xl_mnn_model *m) { delete m; }

int xl_mnn_ports(xl_mnn_model *m, int output) {
    return int(output ? m->outputs.size() : m->inputs.size());
}

int xl_mnn_dim(xl_mnn_model *m, int output, int index, int axis) {
    const auto *p = m->port(output, index);
    if (!p) return -1;
    if (axis == -2) return int(p->count);
    if (axis == -1) return int(p->shape.size());
    return size_t(axis) < p->shape.size() ? p->shape[axis] : -1;
}

const char *xl_mnn_name(xl_mnn_model *m, int output, int index) {
    const auto *p = m->port(output, index);
    return p ? p->name.c_str() : "";
}

xl_mnn_result *xl_mnn_infer_bytes(xl_mnn_model *m, const char *values, size_t size) {
    if (size != m->count * sizeof(float)) return nullptr;
    try {
        // Fill every input on every call, including after an earlier failure.
        for (auto &port : m->inputs) {
            auto *data = port.host->host<float>();
            std::memcpy(data, values, port.count * sizeof(float));
            if (!finite_tensor(data, port.count) || !port.device->copyFromHostTensor(port.host.get())) return nullptr;
            values += port.count * sizeof(float);
        }
        if (m->net->runSession(m->session) != MNN::NO_ERROR) return nullptr;
        auto result = std::make_unique<xl_mnn_result>();
        for (auto &port : m->outputs) {
            if (port.device->shape() != port.device_shape) return nullptr;
            if (!port.device->copyToHostTensor(port.host.get())) return nullptr;
            const auto *data = port.host->host<float>();
            if (!finite_tensor(data, port.count)) return nullptr;
            result->outputs.emplace_back(data, data + port.count);
        }
        return result.release();
    } catch (...) { return nullptr; }
}

xl_mnn_result *xl_mnn_infer(xl_mnn_model *m, const float *values, int count) {
    if (size_t(count) != m->count) return nullptr;
    return xl_mnn_infer_bytes(m, reinterpret_cast<const char *>(values), m->count * sizeof(float));
}

void xl_mnn_release(xl_mnn_result *r) { delete r; }
int xl_mnn_outputs(xl_mnn_result *r) { return int(r->outputs.size()); }

int xl_mnn_size(xl_mnn_result *r, int port) {
    return size_t(port) < r->outputs.size() ? int(r->outputs[port].size()) : -1;
}

double xl_mnn_value(xl_mnn_result *r, int port, int index) {
    if (size_t(port) >= r->outputs.size() || size_t(index) >= r->outputs[port].size()) return 0;
    return r->outputs[port][index];
}

xbytesview xl_mnn_bytes(xl_mnn_result *r, int port) {
    if (size_t(port) >= r->outputs.size()) return {nullptr, 0};
    const auto &values = r->outputs[port];
    return {reinterpret_cast<const unsigned char *>(values.data()), values.size() * sizeof(float)};
}
