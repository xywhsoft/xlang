#include <llama.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

#include "xl_llama.h"

namespace {
constexpr int max_tokens = 32768;
constexpr int max_text = 4 * 1024 * 1024;

struct Runtime {
    Runtime() {
        // This package statically links a private copy of the CPU backend.
        llama_log_set([](ggml_log_level, const char *, void *) {}, nullptr);
        llama_backend_init();
    }
    ~Runtime() { llama_backend_free(); }
};

bool header(const char *path) {
    std::ifstream file(std::filesystem::u8path(path), std::ios::binary);
    char magic[4];
    uint32_t version;
    uint64_t tensors, pairs;
    if (!file.read(magic, 4) || std::memcmp(magic, "GGUF", 4) ||
        !file.read(reinterpret_cast<char *>(&version), 4) || version < 2 || version > 3 ||
        !file.read(reinterpret_cast<char *>(&tensors), 8) ||
        !file.read(reinterpret_cast<char *>(&pairs), 8)) return false;
    return tensors && tensors <= 1000000 && pairs && pairs <= 1000000;
}

bool tokenize(const llama_vocab *vocab, const char *text, size_t size, bool special,
              std::vector<llama_token> &tokens) {
    if (size > max_text) return false;
    tokens.resize(std::min<size_t>(size + 8, max_tokens));
    const int count = llama_tokenize(vocab, text ? text : "", int(size), tokens.data(), int(tokens.size()),
                                     special, false);
    if (count < 0 || count > int(tokens.size())) return false;
    tokens.resize(count);
    return true;
}

bool append_piece(const llama_vocab *vocab, llama_token id, std::string &bytes) {
    char buf[256];
    int n = llama_token_to_piece(vocab, id, buf, sizeof(buf), 0, false);
    if (n >= 0) {
        bytes.append(buf, size_t(n));
    } else {
        if (n < -max_text) return false;
        std::vector<char> piece(size_t(-n));
        if (llama_token_to_piece(vocab, id, piece.data(), -n, 0, false) != -n) return false;
        bytes.append(piece.data(), piece.size());
    }
    return bytes.size() <= max_text;
}
} // namespace

struct xl_llama_model {
    std::shared_ptr<llama_model> model;
    std::shared_ptr<llama_context> ctx;
    const llama_vocab *vocab = nullptr;
    int limit = 0;
};

struct xl_llama_result {
    std::vector<llama_token> tokens;
    std::string bytes;
    int prompt = 0;
    bool stopped = false;
};

xl_llama_model *xl_llama_load(const char *path, int context, int threads) {
    try {
        if (!path || !header(path) || context < 0 || context > max_tokens || threads < 1 || threads > 64) return nullptr;
        static Runtime runtime;
        auto m = std::make_unique<xl_llama_model>();
        auto params = llama_model_default_params();
        params.n_gpu_layers = 0;
        params.check_tensors = true;
        auto *net = llama_model_load_from_file(path, params);
        if (!net) return nullptr;
        m->model.reset(net, llama_model_free);
        if (!llama_model_has_decoder(net) || llama_model_has_encoder(net)) return nullptr;
        m->vocab = llama_model_get_vocab(net);
        if (!m->vocab || llama_vocab_n_tokens(m->vocab) < 1) return nullptr;
        const int trained = llama_model_n_ctx_train(net);
        m->limit = context ? context : std::min(2048, trained);
        if (m->limit < 1 || m->limit > trained) return nullptr;
        auto config = llama_context_default_params();
        config.n_ctx = m->limit;
        config.n_batch = std::min(m->limit, 512);
        config.n_ubatch = config.n_batch;
        config.n_threads = config.n_threads_batch = threads;
        config.flash_attn_type = LLAMA_FLASH_ATTN_TYPE_DISABLED;
        auto *context_handle = llama_init_from_model(net, config);
        if (!context_handle) return nullptr;
        m->ctx.reset(context_handle, llama_free);
        if (!llama_get_memory(context_handle)) return nullptr;
        return m.release();
    } catch (...) { return nullptr; }
}

void xl_llama_close(xl_llama_model *m) { delete m; }
int xl_llama_vocab(xl_llama_model *m) { return llama_vocab_n_tokens(m->vocab); }
int xl_llama_context(xl_llama_model *m) { return m->limit; }

xl_llama_result *xl_llama_encode(xl_llama_model *m, const char *text, size_t size, int special) {
    try {
        auto out = std::make_unique<xl_llama_result>();
        if (!tokenize(m->vocab, text, size, special != 0, out->tokens)) return nullptr;
        return out.release();
    } catch (...) { return nullptr; }
}

xl_llama_result *xl_llama_decode(xl_llama_model *m, const int *ids, int count) {
    try {
        if (count < 0 || count > max_tokens) return nullptr;
        auto out = std::make_unique<xl_llama_result>();
        if (!count) return out.release();
        const int n = xl_llama_vocab(m);
        for (int i = 0; i < count; ++i) if (ids[i] < 0 || ids[i] >= n) return nullptr;
        // In b7551, removing BOS internally disables the tokenizer's leading
        // space removal. Skip it here to round-trip both leading spaces and UTF-8.
        if (llama_vocab_get_add_bos(m->vocab) && ids[0] == llama_vocab_bos(m->vocab)) {
            ++ids;
            if (--count == 0) return out.release();
        }
        std::vector<char> buf(std::min(count * 8, max_text));
        int len = llama_detokenize(m->vocab, ids, count, buf.data(), int(buf.size()), true, false);
        if (len < 0) {
            if (len < -max_text) return nullptr;
            buf.resize(-len);
            len = llama_detokenize(m->vocab, ids, count, buf.data(), int(buf.size()), true, false);
        }
        if (len < 0 || size_t(len) > buf.size()) return nullptr;
        out->bytes.assign(buf.data(), size_t(len));
        return out.release();
    } catch (...) { return nullptr; }
}

// A live stream shares the weights and context, keeping both alive even if the
// model handle is closed. Only one serial decode can own this KV cache.
struct xl_llama_stream {
    xl_llama_model owner;
    std::unique_ptr<llama_sampler, decltype(&llama_sampler_free)> sampler{nullptr, llama_sampler_free};
    int prompt = 0;
    int remaining = 0;
    size_t bytes = 0;
    llama_token pending = -1;
};

int xl_llama_busy(xl_llama_model *m) { return m && m->ctx.use_count() > 1; }

namespace {
int prefill(xl_llama_model *m, const char *text, size_t size, int length) {
    std::vector<llama_token> tokens;
    if (!m || xl_llama_busy(m) || length < 0 || length > m->limit ||
        !tokenize(m->vocab, text, size, true, tokens) || tokens.empty() ||
        int(tokens.size()) > m->limit - length) return 0;
    auto *ctx = m->ctx.get();
    llama_memory_clear(llama_get_memory(ctx), false);
    const int batch = int(llama_n_batch(ctx));
    if (batch < 1) return 0;
    for (int i = 0; i < int(tokens.size()); i += batch) {
        auto input = llama_batch_get_one(tokens.data() + i, std::min(batch, int(tokens.size()) - i));
        if (llama_decode(ctx, input) != 0) return 0;
    }
    return int(tokens.size());
}
} // namespace

xl_llama_stream *xl_llama_start(xl_llama_model *m, const char *text, size_t size, int length,
                                double temperature, int top_k, double top_p, int seed) {
    try {
        if (length < 1 || !std::isfinite(temperature) || temperature < 0 || temperature > 100 ||
            (temperature > 0 && temperature < 1e-6) || top_k < 0 || !std::isfinite(top_p) ||
            top_p < 1e-6 || top_p > 1 || seed < 0) return nullptr;
        const int prompt = prefill(m, text, size, length);
        if (!prompt) return nullptr;
        auto job = std::make_unique<xl_llama_stream>();
        job->owner = *m;
        job->prompt = prompt;
        job->remaining = length;
        job->sampler.reset(llama_sampler_chain_init(llama_sampler_chain_default_params()));
        auto *chain = job->sampler.get();
        if (!chain) return nullptr;
        if (temperature == 0) {
            llama_sampler_chain_add(chain, llama_sampler_init_greedy());
        } else {
            if (top_k > 0) llama_sampler_chain_add(chain, llama_sampler_init_top_k(std::min(top_k, xl_llama_vocab(m))));
            llama_sampler_chain_add(chain, llama_sampler_init_temp(float(temperature)));
            if (top_p < 1) llama_sampler_chain_add(chain, llama_sampler_init_top_p(float(top_p), 1));
            llama_sampler_chain_add(chain, llama_sampler_init_dist(uint32_t(seed)));
        }
        return job.release();
    } catch (...) { return nullptr; }
}

void xl_llama_finish(xl_llama_stream *job) { delete job; }
int xl_llama_input_count(xl_llama_stream *job) { return job->prompt; }

xl_llama_result *xl_llama_read(xl_llama_stream *job, int count) {
    if (!job || count < 1 || count > max_tokens || job->remaining <= 0) return nullptr;
    try {
        auto out = std::make_unique<xl_llama_result>();
        out->prompt = job->prompt;
        auto *ctx = job->owner.ctx.get();
        const auto *vocab = job->owner.vocab;
        const int n = llama_vocab_n_tokens(vocab);
        const int steps = std::min(count, job->remaining);
        for (int i = 0; i < steps; ++i) {
            // Defer the next forward pass until the caller requests another token.
            if (job->pending >= 0 && llama_decode(ctx, llama_batch_get_one(&job->pending, 1)) != 0) {
                job->remaining = 0;
                return nullptr;
            }
            const llama_token token = llama_sampler_sample(job->sampler.get(), ctx, -1);
            if (token < 0 || token >= n) {
                job->remaining = 0;
                return nullptr;
            }
            if (llama_vocab_is_eog(vocab, token)) {
                out->stopped = true;
                job->remaining = 0;
                break;
            }
            if (!append_piece(vocab, token, out->bytes) || job->bytes + out->bytes.size() > max_text) {
                job->remaining = 0;
                return nullptr;
            }
            out->tokens.push_back(token);
            job->pending = token;
            --job->remaining;
        }
        job->bytes += out->bytes.size();
        return out.release();
    } catch (...) {
        job->remaining = 0;
        return nullptr;
    }
}

xl_llama_result *xl_llama_run(xl_llama_model *m, const char *text, size_t size, int length,
                              double temperature, int top_k, double top_p, int seed) {
    try {
        if (length != 0) {
            std::unique_ptr<xl_llama_stream> job(xl_llama_start(m, text, size, length, temperature, top_k, top_p, seed));
            return job ? xl_llama_read(job.get(), length) : nullptr;
        }
        const int prompt = prefill(m, text, size, 0);
        if (!prompt) return nullptr;
        const float *logits = llama_get_logits_ith(m->ctx.get(), -1);
        if (!logits) return nullptr;
        const int n = xl_llama_vocab(m);
        for (int i = 0; i < n; ++i) if (!std::isfinite(logits[i])) return nullptr;
        auto out = std::make_unique<xl_llama_result>();
        out->prompt = prompt;
        out->bytes.assign(reinterpret_cast<const char *>(logits), size_t(n) * sizeof(float));
        return out.release();
    } catch (...) { return nullptr; }
}

void xl_llama_free(xl_llama_result *out) { delete out; }
int xl_llama_count(xl_llama_result *out) { return int(out->tokens.size()); }
int xl_llama_prompt(xl_llama_result *out) { return out->prompt; }
int xl_llama_stopped(xl_llama_result *out) { return out->stopped; }
int xl_llama_id(xl_llama_result *out, int index) {
    return size_t(index) < out->tokens.size() ? out->tokens[index] : -1;
}
xbytesview xl_llama_bytes(xl_llama_result *out) {
    return {reinterpret_cast<const unsigned char *>(out->bytes.data()), out->bytes.size()};
}
