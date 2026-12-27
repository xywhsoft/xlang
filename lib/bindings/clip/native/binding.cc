#define NOMINMAX
#include <windows.h>
#include <wincodec.h>
#include <onnxruntime_cxx_api.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <memory>
#include <vector>

#include "xl_clip.h"

namespace {
constexpr int side = 224;
constexpr size_t plane = side * side;
constexpr int dimension = 512;

bool dimensions(size_t w, size_t h) {
    return w && h && w <= 32768 && h <= 32768 && w * h <= 32u * 1024 * 1024;
}

struct Apartment {
    HRESULT status = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    ~Apartment() { if (SUCCEEDED(status)) CoUninitialize(); }
};

template<class T> struct Interface {
    T *ptr = nullptr;
    Interface() = default;
    Interface(const Interface &) = delete;
    Interface &operator=(const Interface &) = delete;
    ~Interface() { if (ptr) ptr->Release(); }
    T *operator->() { return ptr; }
};

// Decode the first frame, dropping alpha. Retain the stream until CopyPixels finishes.
bool decode(const char *data, size_t size, std::vector<unsigned char> &rgb, int &width, int &height) {
    if (!size || size > 64u * 1024 * 1024) return false;
    Apartment com;
    if (FAILED(com.status) && com.status != RPC_E_CHANGED_MODE) return false;
    Interface<IWICImagingFactory> factory;
    Interface<IWICStream> stream;
    Interface<IWICBitmapDecoder> decoder;
    Interface<IWICBitmapFrameDecode> image;
    Interface<IWICFormatConverter> converter;
    UINT w, h;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory.ptr))) ||
        FAILED(factory->CreateStream(&stream.ptr)) ||
        FAILED(stream->InitializeFromMemory(reinterpret_cast<BYTE *>(const_cast<char *>(data)), DWORD(size))) ||
        FAILED(factory->CreateDecoderFromStream(stream.ptr, nullptr, WICDecodeMetadataCacheOnDemand, &decoder.ptr)) ||
        FAILED(decoder->GetFrame(0, &image.ptr)) || FAILED(image->GetSize(&w, &h)) || !dimensions(w, h) ||
        FAILED(factory->CreateFormatConverter(&converter.ptr)) ||
        FAILED(converter->Initialize(image.ptr, GUID_WICPixelFormat24bppRGB, WICBitmapDitherTypeNone, nullptr,
                                     0.0, WICBitmapPaletteTypeCustom))) return false;
    rgb.resize(w * h * 3);
    width = int(w);
    height = int(h);
    return SUCCEEDED(converter->CopyPixels(nullptr, w * 3, UINT(rgb.size()), rgb.data()));
}

double cubic(double x) {
    x = std::abs(x);
    if (x < 1) return ((1.5 * x - 2.5) * x) * x + 1;
    if (x < 2) return ((-0.5 * x + 2.5) * x - 4) * x + 2;
    return 0;
}

constexpr int unit = 1 << 22;

struct Filter {
    int first;
    std::vector<int> taps;
};

// Only compute the 224 positions retained by the center crop. Widen the
// support on downsampling to avoid aliasing on detailed photographs.
std::vector<Filter> filters(int source, int resized) {
    std::vector<Filter> result(side);
    double ratio = double(source) / resized;
    double radius = std::max(1.0, ratio);
    for (int i = 0; i < side; ++i) {
        auto &f = result[i];
        double center = (i + (resized - side) / 2 + 0.5) * ratio;
        f.first = std::max(0, int(center - radius * 2 + 0.5));
        int end = std::min(source, int(center + radius * 2 + 0.5));
        double sum = 0;
        std::vector<double> coefficients;
        for (int p = f.first; p < end; ++p) {
            double weight = cubic((p + 0.5 - center) / radius);
            coefficients.push_back(weight);
            sum += weight;
        }
        for (double tap : coefficients) f.taps.push_back(int(std::round(unit * tap / sum)));
    }
    return result;
}

unsigned char sample(const unsigned char *row, int stride, const Filter &f) {
    int64_t value = unit / 2;
    for (size_t j = 0; j < f.taps.size(); ++j) value += row[(f.first + j) * stride] * f.taps[j];
    return static_cast<unsigned char>(std::clamp(int(value / unit), 0, 255));
}

std::vector<float> normalize(const unsigned char *rgb, int w, int h) {
    constexpr float mean[] = {0.48145466f, 0.4578275f, 0.40821073f};
    constexpr float deviation[] = {0.26862954f, 0.26130258f, 0.27577711f};
    const int shortest = std::min(w, h);
    auto xs = filters(w, w * side / shortest);
    auto ys = filters(h, h * side / shortest);
    std::vector<unsigned char> rows(side * h * 3);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < side; ++x)
            for (int c = 0; c < 3; ++c)
                rows[(y * side + x) * 3 + c] = sample(rgb + y * w * 3 + c, 3, xs[x]);
    std::vector<float> out(3 * plane);
    for (int y = 0; y < side; ++y)
        for (int x = 0; x < side; ++x)
            for (int c = 0; c < 3; ++c) {
                float value = sample(rows.data() + x * 3 + c, side * 3, ys[y]);
                out[c * plane + y * side + x] = (value / 255.0f - mean[c]) / deviation[c];
            }
    return out;
}

bool port(const Ort::TypeInfo &info, ONNXTensorElementDataType type, std::vector<int64_t> expected) {
    if (info.GetONNXType() != ONNX_TYPE_TENSOR) return false;
    auto desc = info.GetTensorTypeAndShapeInfo();
    if (desc.GetElementType() != type) return false;
    auto shape = desc.GetShape();
    if (shape.size() != expected.size()) return false;
    for (size_t i = 0; i < shape.size(); ++i) if (shape[i] != -1 && shape[i] != expected[i]) return false;
    return true;
}

bool compatible(const Ort::Session &session, bool text) {
    if (session.GetInputCount() != 1 || session.GetOutputCount() != 1) return false;
    Ort::AllocatorWithDefaultOptions allocator;
    if (std::strcmp(session.GetInputNameAllocated(0, allocator).get(), text ? "input_ids" : "pixel_values") ||
        std::strcmp(session.GetOutputNameAllocated(0, allocator).get(), text ? "text_embeds" : "image_embeds") ||
        !port(session.GetOutputTypeInfo(0), ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT, {1, dimension})) return false;
    if (text) return port(session.GetInputTypeInfo(0), ONNX_TENSOR_ELEMENT_DATA_TYPE_INT64, {1, 77});
    return port(session.GetInputTypeInfo(0), ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT, {1, 3, side, side});
}
} // namespace

struct xl_clip_model {
    Ort::Env env{ORT_LOGGING_LEVEL_ERROR, "xlang-clip"};
    Ort::Session text{nullptr};
    Ort::Session vision{nullptr};
};

struct xl_clip_feature {
    std::array<double, dimension> elements;
};

template<typename T, size_t Rank>
static xl_clip_feature *infer(Ort::Session &session, T *data, size_t count,
                              std::array<int64_t, Rank> shape, const char *input, const char *output) {
    auto cpu = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
    auto value = Ort::Value::CreateTensor<T>(cpu, data, count, shape.data(), Rank);
    auto response = session.Run(Ort::RunOptions{nullptr}, &input, &value, 1, &output, 1);
    auto info = response[0].GetTensorTypeAndShapeInfo();
    if (info.GetElementType() != ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT ||
        info.GetShape() != std::vector<int64_t>{1, dimension}) return nullptr;
    const float *raw = response[0].template GetTensorData<float>();
    double sum = 0;
    for (int i = 0; i < dimension; ++i) sum += double(raw[i]) * raw[i];
    if (!(sum > 0) || !std::isfinite(sum)) return nullptr;
    double length = std::sqrt(sum);
    auto feature = std::make_unique<xl_clip_feature>();
    for (int i = 0; i < dimension; ++i) feature->elements[i] = raw[i] / length;
    return feature.release();
}

xl_clip_model *xl_clip_load(const char *text, const char *image, int threads) {
    try {
        if (threads < 1 || threads > 64) return nullptr;
        auto m = std::make_unique<xl_clip_model>();
        Ort::SessionOptions options;
        options.SetIntraOpNumThreads(threads);
        options.SetInterOpNumThreads(1);
        m->text = Ort::Session(m->env, std::filesystem::u8path(text).c_str(), options);
        if (!compatible(m->text, true)) return nullptr;
        m->vision = Ort::Session(m->env, std::filesystem::u8path(image).c_str(), options);
        if (!compatible(m->vision, false)) return nullptr;
        return m.release();
    } catch (...) { return nullptr; }
}

void xl_clip_close(xl_clip_model *m) { delete m; }

xl_clip_feature *xl_clip_text(xl_clip_model *m, const int *ids, int count) {
    try {
        if (count != 77 || ids[0] != 49406) return nullptr;
        int64_t input[77];
        for (int i = 0; i < count; ++i) {
            if (ids[i] < 0 || ids[i] >= 49408) return nullptr;
            input[i] = ids[i];
        }
        return infer<int64_t, 2>(m->text, input, 77, {1, 77}, "input_ids", "text_embeds");
    } catch (...) { return nullptr; }
}

xl_clip_feature *xl_clip_image(xl_clip_model *m, const char *bytes, size_t size, int width, int height) {
    try {
        std::vector<unsigned char> decoded;
        const unsigned char *rgb = reinterpret_cast<const unsigned char *>(bytes);
        if (!width && !height) {
            if (!decode(bytes, size, decoded, width, height)) return nullptr;
            rgb = decoded.data();
        } else if (!dimensions(width, height) || size != size_t(width) * height * 3) {
            return nullptr;
        }
        auto input = normalize(rgb, width, height);
        return infer<float, 4>(m->vision, input.data(), input.size(), {1, 3, side, side}, "pixel_values", "image_embeds");
    } catch (...) { return nullptr; }
}

double xl_clip_value(xl_clip_feature *f, int index) {
    return size_t(index) < dimension ? f->elements[index] : 0;
}

void xl_clip_free(xl_clip_feature *f) { delete f; }
