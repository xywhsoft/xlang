#include <datareader.h>
#include <net.h>
#include <cmath>
#include <cstring>
#include <memory>
#include <sstream>
#include <string>
#include <unordered_set>
#include <vector>

#include "xl_ncnn.h"

namespace {
constexpr int max_values = 16 * 1024 * 1024;

// The caller's bytes may go away as soon as load returns. Make ncnn read the
// weights into its own storage and never hand out borrowed spans via reference().
class Reader final : public ncnn::DataReader {
    const char *data;
    size_t size;
    mutable size_t remaining;
public:
    Reader(const char *p, size_t n) : data(p), size(n), remaining(n) {}
    size_t read(void *dst, size_t n) const override {
        if (n > remaining) return 0;
        if (n) std::memcpy(dst, data + (size - remaining), n);
        remaining -= n;
        return n;
    }
    bool consumed() const { return remaining == 0; }
};

bool finite_values(const float *data, size_t n) {
    for (size_t i = 0; i < n; ++i) if (!std::isfinite(data[i])) return false;
    return true;
}
} // namespace

struct xl_ncnn_model {
    ncnn::Net net;
    struct Shape { int w = 0, h = 0, c = 0; };
    std::vector<Shape> shapes;

    // ncnn reports input names in Input-layer order. Preserve that order and
    // check each declared shape before handing any user data to the extractor.
    bool input_shapes(const char *param) {
        const auto &names = net.input_names();
        std::istringstream lines(param);
        std::string line;
        std::unordered_set<std::string> seen;
        while (std::getline(lines, line)) {
            std::istringstream tokens(line);
            std::string type, name, blob, token;
            int bottoms = 0, tops = 0;
            if (!(tokens >> type) || type != "Input") continue;
            if (!(tokens >> name >> bottoms >> tops >> blob) || bottoms != 0 || tops != 1 ||
                shapes.size() >= names.size() || blob != names[shapes.size()] ||
                !seen.insert(blob).second) return false;
            Shape shape;
            while (tokens >> token) {
                if (token.compare(0, 2, "0=") == 0) shape.w = std::stoi(token.substr(2));
                if (token.compare(0, 2, "1=") == 0) shape.h = std::stoi(token.substr(2));
                if (token.compare(0, 2, "2=") == 0) shape.c = std::stoi(token.substr(2));
                if (token.compare(0, 3, "11=") == 0 && std::stoi(token.substr(3)) != 0) return false;
            }
            shapes.push_back(shape);
        }
        return !shapes.empty() && shapes.size() == names.size();
    }
};

struct xl_ncnn_request {
    xl_ncnn_model *model;
    ncnn::Extractor extractor;
    std::vector<bool> supplied;
    size_t inputs = 0;
    int input_budget = max_values, output_budget = max_values;

    xl_ncnn_request(xl_ncnn_model *owner, bool multiple)
        : model(owner), extractor(owner->net.create_extractor()), supplied(owner->shapes.size()) {
        // Keep intermediate blobs available for other output branches.
        if (multiple) extractor.set_light_mode(false);
    }
};

struct xl_ncnn_output {
    int dims, w, h, c;
    std::vector<float> values;
};

xl_ncnn_model *xl_ncnn_load(const char *param, const char *weights, size_t size) {
    try {
        auto model = std::make_unique<xl_ncnn_model>();
        auto &net = model->net;
        net.opt.num_threads = 1;
        net.opt.use_vulkan_compute = false;
        net.opt.use_packing_layout = false;
        net.opt.use_fp16_storage = false;
        net.opt.use_fp16_arithmetic = false;
        net.opt.use_bf16_storage = false;
        if (net.load_param_mem(param) != 0 || net.output_names().empty() ||
            !model->input_shapes(param)) return nullptr;
        Reader reader(weights, size);
        if (net.load_model(reader) != 0 || !reader.consumed()) return nullptr;
        return model.release();
    } catch (...) { return nullptr; }
}

void xl_ncnn_close(xl_ncnn_model *model) { delete model; }
const char *xl_ncnn_input(xl_ncnn_model *model) { return model->net.input_names()[0]; }
int xl_ncnn_count(xl_ncnn_model *model) { return int(model->net.output_names().size()); }

const char *xl_ncnn_name(xl_ncnn_model *model, int index) {
    const auto &names = model->net.output_names();
    return index >= 0 && size_t(index) < names.size() ? names[index] : "";
}

int xl_ncnn_inputs(xl_ncnn_model *model) { return int(model->shapes.size()); }
const char *xl_ncnn_input_at(xl_ncnn_model *model, int index) {
    const auto &names = model->net.input_names();
    return index >= 0 && size_t(index) < names.size() ? names[index] : "";
}

xl_ncnn_request *xl_ncnn_begin(xl_ncnn_model *model) {
    try { return new xl_ncnn_request(model, true); }
    catch (...) { return nullptr; }
}

void xl_ncnn_end(xl_ncnn_request *request) { delete request; }

int xl_ncnn_put(xl_ncnn_request *request, const char *name, const char *data, size_t bytes,
                int width, int height, int channels) {
    if (!data || !name || width < 1 || width > max_values || height < 0 || channels < 0 ||
        (channels && !height)) return 0;
    const int h = height ? height : 1;
    const int c = channels ? channels : 1;
    if (h > max_values / width || c > request->input_budget / (width * h) ||
        bytes != size_t(width * h * c) * sizeof(float)) return 0;
    const auto &names = request->model->net.input_names();
    size_t slot = 0;
    while (slot < names.size() && std::strcmp(names[slot], name) != 0) ++slot;
    if (slot == names.size() || request->supplied[slot]) return 0;
    const auto &shape = request->model->shapes[slot];
    if ((shape.w > 0 && shape.w != width) || (shape.h > 0 && shape.h != height) ||
        (shape.c > 0 && shape.c != channels)) return 0;
    try {
        ncnn::Mat in;
        if (channels) in.create(width, height, channels);
        else if (height) in.create(width, height);
        else in.create(width);
        if (in.empty()) return 0;
        // Byte arrays need not be aligned. Validate using the aligned copy
        // and skip ncnn's internal channel padding on both input and output.
        const size_t plane = size_t(width) * h;
        for (int q = 0; q < c; ++q) {
            void *dest = channels ? in.channel(q).data : in.data;
            std::memcpy(dest, data + q * plane * sizeof(float), plane * sizeof(float));
            if (!finite_values(static_cast<const float *>(dest), plane)) return 0;
        }
        if (request->extractor.input(name, in) != 0) return 0;
        request->supplied[slot] = true;
        ++request->inputs;
        request->input_budget -= width * h * c;
        return 1;
    } catch (...) { return 0; }
}

int xl_ncnn_put_values(xl_ncnn_request *request, const char *name, const float *data, int count,
                       int width, int height, int channels) {
    return count > 0 && count <= max_values &&
           xl_ncnn_put(request, name, reinterpret_cast<const char *>(data), size_t(count) * sizeof(float),
                       width, height, channels);
}

xl_ncnn_output *xl_ncnn_get(xl_ncnn_request *request, const char *output) {
    if (request->inputs != request->supplied.size() || !output) return nullptr;
    try {
        const auto &names = request->model->net.output_names();
        const char *target = nullptr;
        if (!*output && names.size() == 1) target = names.front();
        for (const char *name : names) if (std::strcmp(name, output) == 0) target = name;
        if (!target) return nullptr;
        ncnn::Mat out;
        if (request->extractor.extract(target, out) != 0 ||
            out.empty() || out.dims < 1 || out.dims > 3 || out.elempack != 1 || out.elemsize != 4u)
            return nullptr;
        if (out.w < 1 || out.h < 1 || out.c < 1 || out.h > max_values / out.w ||
            out.c > request->output_budget / (out.w * out.h)) return nullptr;
        auto result = std::make_unique<xl_ncnn_output>();
        result->dims = out.dims;
        result->w = out.w;
        result->h = out.h;
        result->c = out.c;
        const size_t plane = size_t(out.w) * out.h;
        result->values.resize(plane * out.c);
        for (int q = 0; q < out.c; ++q) {
            const void *src = out.dims == 3 ? out.channel(q).data : out.data;
            std::memcpy(result->values.data() + plane * q, src, plane * sizeof(float));
        }
        if (!finite_values(result->values.data(), result->values.size())) return nullptr;
        request->output_budget -= int(result->values.size());
        return result.release();
    } catch (...) { return nullptr; }
}

xl_ncnn_output *xl_ncnn_infer(xl_ncnn_model *model, const float *data, int count,
                              int width, int height, int channels, const char *output) {
    if (xl_ncnn_inputs(model) != 1) return nullptr;
    try {
        xl_ncnn_request request(model, false);
        if (!xl_ncnn_put_values(&request, xl_ncnn_input(model), data, count, width, height, channels)) return nullptr;
        return xl_ncnn_get(&request, output);
    } catch (...) { return nullptr; }
}

void xl_ncnn_release(xl_ncnn_output *result) { delete result; }

int xl_ncnn_dim(xl_ncnn_output *result, int axis) {
    switch (axis) {
    case 0: return result->dims;
    case 1: return result->w;
    case 2: return result->h;
    case 3: return result->c;
    default: return int(result->values.size());
    }
}

double xl_ncnn_value(xl_ncnn_output *result, int index) {
    return index >= 0 && size_t(index) < result->values.size() ? result->values[index] : 0;
}

xbytesview xl_ncnn_bytes(xl_ncnn_output *result) {
    return {reinterpret_cast<const unsigned char *>(result->values.data()), result->values.size() * sizeof(float)};
}
