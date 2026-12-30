#include <flatbuffers/idl.h>
#include <flatbuffers/reflection.h>
#include <flatbuffers/util.h>

#include <cstring>
#include <memory>
#include <string>

#include "xl_flatbuffers.h"

namespace {
namespace fb = flatbuffers;
namespace rf = reflection;

// This package accepts self-contained schema text. Never resolve include
// directives relative to the application's current working directory.
void disable_files() {
    static const bool configured = [] {
        fb::SetFileExistsFunction([](const char *) { return false; });
        fb::SetLoadFileFunction([](const char *, bool, std::string *) { return false; });
        return true;
    }();
    (void)configured;
}

xstrview view(const std::string &s) { return {s.data(), s.size()}; }

// Check every indirect field before pointer-based reflection. In particular,
// a required string/vector cannot be absent, even when its default is empty.
struct Layout {
    const rf::Schema &schema;
    const uint8_t *data;
    size_t size;
    size_t tables = 0;

    template<typename T> T read(size_t pos) const {
        return fb::ReadScalar<T>(data + pos);
    }

    bool offset(size_t field, size_t &target) const {
        const uint32_t delta = read<uint32_t>(field);
        if (delta < 4 || delta > size - field - 4) return false;
        target = field + delta;
        return target % 4 == 0;
    }

    bool indirect(size_t field, rf::BaseType kind, int index, size_t depth) {
        size_t pos;
        if (!offset(field, pos)) return false;
        if (kind == rf::String) {
            const size_t length = read<uint32_t>(pos);
            return length < size - pos - 4 && data[pos + 4 + length] == 0;
        }
        return table(pos, *schema.objects()->Get(index), depth + 1);
    }

    bool vector(size_t field, const rf::Type &type, size_t depth) {
        size_t pos;
        if (!offset(field, pos)) return false;
        const auto element = type.element();
        const size_t width = fb::GetTypeSizeInline(element, type.index(), schema);
        const size_t count = read<uint32_t>(pos);
        if (!width || count > (size - pos - 4) / width) return false;
        if (element == rf::String ||
            (element == rf::Obj && !schema.objects()->Get(type.index())->is_struct())) {
            for (size_t i = 0; i < count; ++i)
                if (!indirect(pos + 4 + i * width, element, type.index(), depth)) return false;
        }
        return true;
    }

    // The union discriminator is in the vtable slot immediately preceding the
    // payload. Validate the pair before the generic reflection reader sees it.
    bool unionValue(size_t field, uint8_t tag, const rf::Enum &types, size_t depth) {
        if (!tag || tag >= types.values()->size()) return false;
        const auto *type = types.values()->Get(tag)->union_type();
        if (!type) return false;
        if (type->base_type() == rf::String)
            return indirect(field, rf::String, -1, depth);
        if (type->base_type() != rf::Obj) return false;
        const auto &object = *schema.objects()->Get(type->index());
        if (!object.is_struct()) return indirect(field, rf::Obj, type->index(), depth);
        // Unlike inline fields, a struct in a union is stored behind an offset.
        const size_t delta = read<uint32_t>(field);
        if (delta < 4 || delta > size - field) return false;
        const size_t target = field + delta;
        return object.minalign() > 0 && target % object.minalign() == 0 &&
               static_cast<size_t>(object.bytesize()) <= size - target;
    }

    bool unionPair(size_t pos, size_t bytes, size_t tag, size_t value,
                   const rf::Type &type, size_t depth) {
        const auto &types = *schema.enums()->Get(type.index());
        const bool many = type.base_type() == rf::Vector;
        if (tag && (tag < 4 || tag >= bytes || (many && bytes - tag < 4))) return false;
        if (value && (value < 4 || value > bytes - 4)) return false;
        if (!many) {
            uint8_t kind = tag ? data[pos + tag] : 0;
            if (!value) return kind == 0;
            return unionValue(pos + value, kind, types, depth);
        }
        if (!value || !tag) return !value && !tag;
        size_t tags, values;
        if (!offset(pos + tag, tags) || !offset(pos + value, values)) return false;
        const size_t count = read<uint32_t>(tags);
        if (read<uint32_t>(values) != count || count > size - tags - 4 ||
            count > (size - values - 4) / 4) return false;
        for (size_t i = 0; i < count; ++i)
            if (!unionValue(values + 4 + 4 * i, data[tags + 4 + i], types, depth)) return false;
        return true;
    }

    bool table(size_t pos, const rf::Object &object, size_t depth) {
        if (depth > 64 || ++tables > 1000000) return false;
        const int64_t base = static_cast<int64_t>(pos) - read<int32_t>(pos);
        if (base < 0 || static_cast<size_t>(base) > size - 4 || base % 2) return false;
        const size_t vtable = static_cast<size_t>(base);
        const size_t slots = read<uint16_t>(vtable);
        const size_t bytes = read<uint16_t>(vtable + 2);
        if (slots < 4 || slots % 2 || slots > size - vtable || bytes < 4 || bytes > size - pos)
            return false;
        for (const auto *field : *object.fields()) {
            const auto slot = field->offset();
            const size_t delta = slot < slots ? read<uint16_t>(vtable + slot) : 0;
            const auto &type = *field->type();
            const auto kind = type.base_type();
            if (!delta && field->required()) return false;
            if (kind == rf::Union || (kind == rf::Vector && type.element() == rf::Union)) {
                if (slot < 6) return false;
                const size_t tagSlot = slot - sizeof(uint16_t);
                const size_t tag = tagSlot < slots ? read<uint16_t>(vtable + tagSlot) : 0;
                if (!unionPair(pos, bytes, tag, delta, type, depth)) return false;
                continue;
            }
            if (!delta) continue;
            const size_t width = fb::GetTypeSizeInline(kind, type.index(), schema);
            if (!width || delta < 4 || delta > bytes || width > bytes - delta) return false;
            if (kind == rf::Vector) {
                if (!vector(pos + delta, type, depth)) return false;
            } else if (kind == rf::String ||
                       (kind == rf::Obj && !schema.objects()->Get(type.index())->is_struct())) {
                if (!indirect(pos + delta, kind, type.index(), depth)) return false;
            }
        }
        return true;
    }

    bool verify(const std::string &id, bool prefixed) {
        if (size < 12 || size >= FLATBUFFERS_MAX_BUFFER_SIZE) return false;
        if (prefixed && read<uint32_t>(0) != size - 4) return false;
        const size_t start = prefixed ? 4 : 0;
        if (!id.empty() && std::memcmp(data + start + 4, id.data(), 4)) return false;
        size_t root;
        if (!offset(start, root) || root < start + 4 + id.size()) return false;
        const auto &object = *schema.root_table();
        if (!table(root, object, 1)) return false;
        return prefixed ? fb::VerifySizePrefixed(schema, object, data, size)
                        : fb::Verify(schema, object, data, size);
    }
};

struct Schema {
    fb::Parser parser;
    std::unique_ptr<fb::Parser> encoder;
    const rf::Schema *reflection = nullptr;
    std::string text;
    std::string error;

    void init(const char *definition, bool prefixed, bool defaults) {
        // Select the C++ feature set for unions containing structs or strings.
        parser.opts.lang_to_generate = fb::IDLOptions::kCpp;
        parser.opts.strict_json = true;
        parser.opts.indent_step = -1;
        // Natural UTF-8 mode also passes embedded control bytes through.
        // Use JSON escapes so e.g. an embedded NUL remains representable.
        parser.opts.natural_utf8 = false;
        parser.opts.output_default_scalars_in_json = defaults;
        if (!parser.Parse(definition)) {
            error = parser.error_.empty() ? "Invalid schema" : parser.error_;
            return;
        }
        if (!parser.root_struct_def_ || parser.root_struct_def_->fixed || parser.builder_.GetSize()) {
            error = "Expected a standalone schema with a root table";
            return;
        }
        for (auto *object : parser.structs_.vec) {
            for (auto *field : object->fields.vec) {
                const auto &type = field->value.type;
                if (field->flexbuffer || field->nested_flatbuffer || field->offset64 ||
                    type.base_type == fb::BASE_TYPE_VECTOR64) {
                    error = "Unsupported field type: " + field->name;
                    return;
                }
            }
        }
        parser.Serialize();
        reflection = rf::GetSchema(parser.builder_.GetBufferPointer());
        // This version of the upstream reflection verifier indexes the union
        // member array directly with its tag. Sparse tags need a different reader.
        for (const auto *enumeration : *reflection->enums()) {
            if (!enumeration->is_union()) continue;
            const auto *members = enumeration->values();
            for (size_t i = 0; i < members->size(); ++i) {
                const auto *member = members->Get(static_cast<fb::uoffset_t>(i));
                if (i > 255 || member->value() != static_cast<int64_t>(i)) {
                    error = "Expected consecutive union tags starting at NONE";
                    return;
                }
            }
        }
        parser.opts.size_prefixed = prefixed;
    }

    bool valid(const uint8_t *data, size_t length) const {
        return Layout{*reflection, data, length}.verify(parser.file_identifier_, parser.opts.size_prefixed);
    }

    bool encode(const char *json) {
        // Discard a failed parser so partially parsed values cannot enter a later record.
        if (!encoder) {
            encoder = std::make_unique<fb::Parser>(parser.opts);
            if (!encoder->Deserialize(reflection)) {
                encoder.reset();
                error = "Cannot initialize JSON encoder";
                return false;
            }
        }
        if (!encoder->ParseJson(json)) {
            error = encoder->error_;
            encoder.reset();
            return false;
        }
        const auto &builder = encoder->builder_;
        if (!valid(builder.GetBufferPointer(), builder.GetSize())) {
            error = "Encoded data failed schema verification";
            encoder.reset();
            return false;
        }
        return true;
    }
};
} // namespace

void *xl_fb_open(const char *definition, int prefixed, int defaults) {
    try {
        disable_files();
        auto s = std::make_unique<Schema>();
        s->init(definition, prefixed != 0, defaults != 0);
        return s.release();
    } catch (...) { return nullptr; }
}

void xl_fb_close(void *handle) { delete static_cast<Schema *>(handle); }
xstrview xl_fb_error(void *handle) { return view(static_cast<Schema *>(handle)->error); }
xstrview xl_fb_identifier(void *handle) { return view(static_cast<Schema *>(handle)->parser.file_identifier_); }
xstrview xl_fb_text(void *handle) { return view(static_cast<Schema *>(handle)->text); }

xbytesview xl_fb_schema(void *handle) {
    const auto &builder = static_cast<Schema *>(handle)->parser.builder_;
    return {builder.GetBufferPointer(), builder.GetSize()};
}

int xl_fb_encode(void *handle, const char *json) {
    auto &s = *static_cast<Schema *>(handle);
    try {
        s.error.clear();
        return s.encode(json) ? 1 : 0;
    } catch (...) {
        s.encoder.reset();
        s.error.clear();
        return -1;
    }
}

xbytesview xl_fb_bytes(void *handle) {
    const auto &builder = static_cast<Schema *>(handle)->encoder->builder_;
    return {builder.GetBufferPointer(), builder.GetSize()};
}

int xl_fb_read(void *handle, const char *data, size_t length, int decode) {
    auto &s = *static_cast<Schema *>(handle);
    try {
        s.error.clear();
        if (!s.valid(reinterpret_cast<const uint8_t *>(data), length)) return 0;
        if (decode) {
            s.text.clear();
            if (const char *error = fb::GenText(s.parser, data, &s.text)) {
                s.error = error;
                return 0;
            }
        }
        return 1;
    } catch (...) { return -1; }
}
