#include <datareader.h>
#include <net.h>
#include <cmath>
#include <cstring>
#include <memory>
#include <sstream>
#include <string>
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
    int w = 0, h = 0, c = 0;

    // Extractor::input accepts arbitrary sizes, including ones that don't
    // match a fixed Input layer. Check declared axes before execution.
    bool input_shape(const char *param) {
        std::istringstream lines(param);
        std::string line;
        while (std::getline(lines, line)) {
            std::istringstream tokens(line);
            std::string type, name, blob, token;
            int bottoms = 0, tops = 0;
            if (!(tokens >> type) || type != "Input") continue;
            if (!(tokens >> name >> bottoms >> tops >> blob) || bottoms != 0 || tops != 1 ||
                blob != net.input_names()[0]) return false;
            while (tokens >> token) {
                if (token.compare(0, 2, "0=") == 0) w = std::stoi(token.substr(2));
                if (token.compare(0, 2, "1=") == 0) h = std::stoi(token.substr(2));
                if (token.compare(0, 2, "2=") == 0) c = std::stoi(token.substr(2));
                if (token.compare(0, 3, "11=") == 0 && std::stoi(token.substr(3)) != 0) return false;
            }
            return true;
        }
        return false;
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
        if (net.load_param_mem(param) != 0 || net.input_names().size() != 1 ||
            net.output_names().empty() || !model->input_shape(param)) return nullptr;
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

xl_ncnn_output *xl_ncnn_infer(xl_ncnn_model *model, const float *data, int count,
                              int width, int height, int channels, const char *output) {
    if (width < 1 || width > max_values || height < 0 || channels < 0 || (channels && !height)) return nullptr;
    const int h = height ? height : 1;
    const int c = channels ? channels : 1;
    if (h > max_values / width || c > max_values / (width * h) || count != width * h * c) return nullptr;
    if ((model->w > 0 && model->w != width) || (model->h > 0 && model->h != height) ||
        (model->c > 0 && model->c != channels) || !finite_values(data, count)) return nullptr;
    try {
        const auto &names = model->net.output_names();
        const char *target = nullptr;
        if (!*output && names.size() == 1) target = names.front();
        for (const char *name : names) if (std::strcmp(name, output) == 0) target = name;
        if (!target) return nullptr;

        ncnn::Mat in;
        if (channels) in.create(width, height, channels);
        else if (height) in.create(width, height);
        else in.create(width);
        if (in.empty()) return nullptr;
        // In a three-dimensional Mat each channel may end with alignment padding.
        for (int q = 0; q < c; ++q) {
            void *dest = channels ? in.channel(q).data : in.data;
            std::memcpy(dest, data + q * width * h, size_t(width * h) * sizeof(float));
        }
        auto extractor = model->net.create_extractor();
        ncnn::Mat out;
        if (extractor.input(xl_ncnn_input(model), in) != 0 || extractor.extract(target, out) != 0 ||
            out.empty() || out.dims < 1 || out.dims > 3 || out.elempack != 1 || out.elemsize != 4u)
            return nullptr;
        if (out.w < 1 || out.h < 1 || out.c < 1 || out.h > max_values / out.w ||
            out.c > max_values / (out.w * out.h)) return nullptr;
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
        return result.release();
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
