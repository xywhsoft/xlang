#include <sentencepiece_processor.h>
#include <sentencepiece.pb.h>
#include <sentencepiece_model.pb.h>
#include <sentencepiece_trainer.h>
#include <cmath>
#include <limits>
#include <memory>
#include <mutex>
#include <vector>

#include "xl_sentencepiece.h"

namespace {
using Processor = sentencepiece::SentencePieceProcessor;

struct Result {
    sentencepiece::SentencePieceText tokens;
    std::unique_ptr<sentencepiece::NBestSentencePieceText> choices;
    std::string text;
    std::vector<std::string> pieces;
};

xstrview view(const std::string &s) {
    return {s.c_str(), s.size()};
}

bool valid_input(const char *p, size_t size) {
    return (p || size == 0) && size <= std::numeric_limits<int>::max();
}
}

void *xl_spm_load(const char *data, size_t size) {
    if (!size || !valid_input(data, size)) return nullptr;
    try {
        auto processor = std::make_unique<Processor>();
        if (!processor->LoadFromSerializedProto({data, size}).ok() || processor->GetPieceSize() <= 0)
            return nullptr;
        return processor.release();
    } catch (...) { return nullptr; }
}

void xl_spm_close(void *handle) { delete static_cast<Processor *>(handle); }

int xl_spm_size(void *handle) {
    return handle ? static_cast<Processor *>(handle)->GetPieceSize() : 0;
}

int xl_spm_special(void *handle, int kind) {
    auto *processor = static_cast<Processor *>(handle);
    if (!processor) return -1;
    switch (kind) {
        case 0: return processor->unk_id();
        case 1: return processor->bos_id();
        case 2: return processor->eos_id();
        case 3: return processor->pad_id();
        default: return -1;
    }
}

int xl_spm_lookup(void *handle, const char *piece, size_t size) {
    if (!handle || !valid_input(piece, size)) return -1;
    try {
        return static_cast<Processor *>(handle)->PieceToId({piece ? piece : "", size});
    } catch (...) { return -1; }
}

xstrview xl_spm_piece(void *handle, int id) {
    if (id < 0 || id >= xl_spm_size(handle)) return {};
    return view(static_cast<Processor *>(handle)->IdToPiece(id));
}

void *xl_spm_encode(void *handle, const char *text, size_t size) {
    if (!handle || !valid_input(text, size)) return nullptr;
    try {
        auto output = std::make_unique<Result>();
        auto status = static_cast<Processor *>(handle)->Encode({text ? text : "", size}, &output->tokens);
        return status.ok() ? output.release() : nullptr;
    } catch (...) { return nullptr; }
}

int xl_spm_kind(void *handle) {
    if (!handle) return 0;
    return static_cast<Processor *>(handle)->model_proto().trainer_spec().model_type();
}

void *xl_spm_sample(void *handle, const char *text, size_t size, int limit, double alpha) {
    const int kind = xl_spm_kind(handle);
    if (!valid_input(text, size) || !std::isfinite(alpha) || alpha < 0 || alpha > 1.0e6 ||
        (limit != -1 && (limit < 1 || limit > 512)) ||
        (kind != 1 && (kind != 2 || limit != -1 || alpha > 1.0))) return nullptr;
    try {
        auto output = std::make_unique<Result>();
        auto *processor = static_cast<Processor *>(handle);
        auto status = processor->SampleEncode({text ? text : "", size}, limit, static_cast<float>(alpha),
                                               &output->tokens);
        return status.ok() ? output.release() : nullptr;
    } catch (...) { return nullptr; }
}

void *xl_spm_nbest(void *handle, const char *text, size_t size, int limit) {
    if (xl_spm_kind(handle) != 1 || !valid_input(text, size) || limit < 1 || limit > 1024) return nullptr;
    try {
        auto output = std::make_unique<Result>();
        output->choices = std::make_unique<sentencepiece::NBestSentencePieceText>();
        auto *processor = static_cast<Processor *>(handle);
        auto status = processor->NBestEncode({text ? text : "", size}, limit, output->choices.get());
        return status.ok() ? output.release() : nullptr;
    } catch (...) { return nullptr; }
}

int xl_spm_choices(void *result) {
    auto *output = static_cast<Result *>(result);
    return output && output->choices ? output->choices->nbests_size() : 0;
}

// Transfer each ranked sequence once, into a normal result owned by xlang.
void *xl_spm_take(void *result, int index) {
    if (index < 0 || index >= xl_spm_choices(result)) return nullptr;
    try {
        auto output = std::make_unique<Result>();
        output->tokens.Swap(static_cast<Result *>(result)->choices->mutable_nbests(index));
        return output.release();
    } catch (...) { return nullptr; }
}

double xl_spm_score(void *result) {
    return result ? static_cast<Result *>(result)->tokens.score() : 0;
}

namespace {
class Corpus final : public sentencepiece::SentenceIterator {
    const std::vector<std::string> &rows;
    size_t index = 0;
public:
    explicit Corpus(const std::vector<std::string> &input) : rows(input) {}
    bool done() const override { return index >= rows.size(); }
    void Next() override { ++index; }
    const std::string &value() const override { return rows.at(index); }
    sentencepiece::util::Status status() const override { return sentencepiece::util::Status(); }
};
}

int xl_spm_train(void *result, int kind, int vocabulary) {
    auto *data = static_cast<Result *>(result);
    if (!data || data->pieces.empty() || (kind != 1 && kind != 2) || vocabulary < 4) return 0;
    try {
        // This DLL contains a private copy. Keep training progress off stderr.
        static std::once_flag logging;
        std::call_once(logging, [] { sentencepiece::SetMinLogLevel(1); });
        Corpus corpus(data->pieces);
        sentencepiece::TrainerSpec spec;
        spec.set_model_type(kind == 1 ? sentencepiece::TrainerSpec::UNIGRAM : sentencepiece::TrainerSpec::BPE);
        spec.set_vocab_size(vocabulary);
        spec.set_hard_vocab_limit(false);
        spec.set_character_coverage(1.0);
        spec.set_num_threads(1);
        spec.set_max_sentence_length(4096);
        spec.set_shuffle_input_sentence(false);
        data->text.clear();
        auto status = sentencepiece::SentencePieceTrainer::Train(spec, &corpus, &data->text);
        if (!status.ok() || data->text.empty()) return 0;
        Processor validator;
        return validator.LoadFromSerializedProto(data->text).ok() && validator.GetPieceSize() > 0;
    } catch (...) { return -1; }
}

xbytesview xl_spm_model(void *result) {
    if (!result) return {};
    const auto &bytes = static_cast<Result *>(result)->text;
    return {reinterpret_cast<const unsigned char *>(bytes.data()), bytes.size()};
}

void *xl_spm_normalize(void *handle, const char *text, size_t size) {
    if (!handle || !valid_input(text, size)) return nullptr;
    try {
        auto output = std::make_unique<Result>();
        auto status = static_cast<Processor *>(handle)->Normalize({text ? text : "", size}, &output->text);
        return status.ok() ? output.release() : nullptr;
    } catch (...) { return nullptr; }
}

void *xl_spm_decode(void *handle, const int *ids, int count) {
    if (!handle || count < 0 || (!ids && count)) return nullptr;
    try {
        int size = xl_spm_size(handle);
        for (int i = 0; i < count; ++i)
            if (ids[i] < 0 || ids[i] >= size) return nullptr;
        auto output = std::make_unique<Result>();
        std::vector<int> sequence;
        if (count) sequence.assign(ids, ids + count);
        auto status = static_cast<Processor *>(handle)->Decode(sequence, &output->text);
        return status.ok() ? output.release() : nullptr;
    } catch (...) { return nullptr; }
}

void *xl_spm_buffer(void) {
    try { return new Result(); } catch (...) { return nullptr; }
}

int xl_spm_append(void *result, const char *piece, size_t size) {
    if (!result || !size || !valid_input(piece, size)) return 0;
    try {
        static_cast<Result *>(result)->pieces.emplace_back(piece, size);
        return 1;
    } catch (...) { return 0; }
}

int xl_spm_decode_pieces(void *handle, void *result) {
    if (!handle || !result) return 0;
    try {
        auto *output = static_cast<Result *>(result);
        return static_cast<Processor *>(handle)->Decode(output->pieces, &output->text).ok();
    } catch (...) { return 0; }
}

int xl_spm_count(void *result) {
    return result ? static_cast<Result *>(result)->tokens.pieces_size() : 0;
}

int xl_spm_field(void *result, int index, int field) {
    if (index < 0 || index >= xl_spm_count(result)) return -1;
    const auto &piece = static_cast<Result *>(result)->tokens.pieces(index);
    switch (field) {
        case 0: return static_cast<int>(piece.id());
        case 1: return static_cast<int>(piece.begin());
        case 2: return static_cast<int>(piece.end());
        default: return -1;
    }
}

// xlang copies the length-delimited UTF-8 view before freeing the result.
xstrview xl_spm_text(void *result, int index, int field) {
    auto *output = static_cast<Result *>(result);
    if (output && field == 0) return view(output->text);
    if (index < 0 || index >= xl_spm_count(result)) return {};
    const auto &piece = output->tokens.pieces(index);
    return field == 1 ? view(piece.piece()) : view(piece.surface());
}

void xl_spm_free(void *result) { delete static_cast<Result *>(result); }
