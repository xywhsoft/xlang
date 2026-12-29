#include <taglib/audioproperties.h>
#include <taglib/fileref.h>
#include <taglib/tfile.h>
#include <taglib/tbytevectorstream.h>
#include <taglib/tpropertymap.h>
#include <taglib/tvariant.h>

#include <filesystem>
#include <limits>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "xl_taglib.h"

namespace fs = std::filesystem;

namespace {
using TagLib::ByteVector;
using TagLib::FileRef;
using TagLib::PropertyMap;
using TagLib::String;
using TagLib::StringList;
using TagLib::VariantMap;

String utf8(const char *text) { return String(text, String::UTF8); }

xstrview view(const std::string &text) {
    return {text.c_str(), text.size()};
}

struct Audio {
    fs::path source;
    fs::file_time_type stamp;
    uintmax_t size = 0;
    ByteVector original;
    ByteVector encoded;
    int duration;
    int rate;
    int channels;
    int bitrate;
    PropertyMap tags;
    std::set<String> changed;
    std::vector<VariantMap> pictures;
    bool pictures_changed = false;
    StringList pending;
    std::vector<std::string> items;
    ByteVector data;
    std::string error;

    bool unchanged() const {
        return fs::file_size(source) == size && fs::last_write_time(source) == stamp;
    }

    int fail(const char *reason) {
        error = reason;
        return 0;
    }

    bool valid(const FileRef &file) const {
        return !file.isNull() && file.file()->isValid() && file.audioProperties() &&
               file.audioProperties()->channels() > 0 && file.audioProperties()->sampleRate() > 0;
    }

    bool snapshot(FileRef &file) {
        if (!valid(file)) return false;
        duration = file.audioProperties()->lengthInMilliseconds();
        rate = file.audioProperties()->sampleRate();
        channels = file.audioProperties()->channels();
        bitrate = file.audioProperties()->bitrate();
        tags = file.properties();
        const auto images = file.complexProperties("PICTURE");
        pictures.assign(images.begin(), images.end());
        return true;
    }

    int apply(FileRef &file) {
        if (!valid(file) || file.file()->readOnly()) return fail("Cannot edit audio copy");
        if (!changed.empty() && !file.setProperties(tags).isEmpty())
            return fail("Tag format cannot represent all requested fields");
        if (pictures_changed) {
            TagLib::List<VariantMap> images;
            for (const auto &image : pictures) images.append(image);
            if (!file.setComplexProperties("PICTURE", images))
                return fail("Cannot write pictures in this audio format");
        }
        if (!file.save()) return fail("TagLib could not save the audio copy");
        return 1;
    }

    int matches(FileRef &verify) {
        if (!valid(verify) || verify.audioProperties()->sampleRate() != rate ||
            verify.audioProperties()->channels() != channels)
            return fail("Audio properties changed during save");
        const auto actual = verify.properties();
        if (!actual.contains(tags)) return fail("Tag values changed during save");
        for (const auto &key : changed)
            if (!tags.contains(key) && actual.contains(key)) return fail("Cannot remove tag");
        const auto images = verify.complexProperties("PICTURE");
        if (images.size() != pictures.size()) return fail("Picture count changed during save");
        size_t i = 0;
        for (const auto &image : images) {
            const auto &expected = pictures[i++];
            if (image.value("data").toByteVector() != expected.value("data").toByteVector())
                return fail("Picture data changed during save");
            for (const char *field : {"mimeType", "description", "pictureType"}) {
                auto value = expected.value(field).toString();
                if (!value.isEmpty() && image.value(field).toString() != value)
                    return fail("Audio format cannot preserve the picture metadata");
            }
        }
        return 1;
    }

    // The source stays closed during editing. A failed save only affects the staging file.
    int stage(const fs::path &path) {
        if (source.empty()) return fail("Use saveBytes for in-memory audio");
        if (!unchanged()) return fail("Source changed during editing");
        if (!fs::copy_file(source, path, fs::copy_options::overwrite_existing))
            return fail("Cannot copy source for editing");
        if (!changed.empty() || pictures_changed) {
            FileRef file(path.c_str());
            if (!apply(file)) return 0;
        }
        FileRef verify(path.c_str());
        if (!matches(verify)) return 0;
        if (!unchanged()) return fail("Source changed during save");
        return 1;
    }

    // Stage each attempt in a separate stream. A failed write leaves the
    // original snapshot intact for the next attempt.
    int encode() {
        if (original.isEmpty()) return fail("Use save or saveAs for file-backed audio");
        encoded.clear();
        TagLib::ByteVectorStream copy(original);
        if (!changed.empty() || pictures_changed) {
            FileRef file(&copy);
            if (!apply(file)) return 0;
        }
        copy.seek(0);
        FileRef verify(&copy);
        if (!matches(verify)) return 0;
        encoded = *copy.data();
        return 1;
    }
};
} // namespace

void *xl_tag_open(const char *path) {
    if (!path || !*path) return nullptr;
    try {
        auto a = std::make_unique<Audio>();
        a->source = fs::u8path(path);
        if (!fs::is_regular_file(a->source)) return nullptr;
        a->size = fs::file_size(a->source);
        a->stamp = fs::last_write_time(a->source);
        FileRef file(a->source.c_str(), true, TagLib::AudioProperties::Accurate);
        return a->snapshot(file) && a->unchanged() ? a.release() : nullptr;
    } catch (...) { return nullptr; }
}

void *xl_tag_open_bytes(const char *data, size_t length) {
    if (!data || length == 0 || length > 512u * 1024u * 1024u) return nullptr;
    try {
        auto a = std::make_unique<Audio>();
        a->original = ByteVector(data, static_cast<unsigned int>(length));
        TagLib::ByteVectorStream input(a->original);
        FileRef file(&input, true, TagLib::AudioProperties::Accurate);
        return a->snapshot(file) ? a.release() : nullptr;
    } catch (...) { return nullptr; }
}

int xl_tag_encode(void *handle) {
    auto *a = static_cast<Audio *>(handle);
    if (!a) return 0;
    try { return a->encode(); }
    catch (...) {
        a->error.clear();
        return 0;
    }
}

xbytesview xl_tag_encoded(void *handle) {
    const auto *a = static_cast<const Audio *>(handle);
    if (!a || a->encoded.isEmpty()) return {nullptr, 0};
    return {reinterpret_cast<const unsigned char *>(a->encoded.data()), a->encoded.size()};
}

void xl_tag_close(void *handle) { delete static_cast<Audio *>(handle); }

int xl_tag_info(void *handle, int field) {
    auto *a = static_cast<Audio *>(handle);
    if (!a) return -1;
    switch (field) {
        case 0: return a->duration;
        case 1: return a->rate;
        case 2: return a->channels;
        case 3: return a->bitrate;
        case 4: return static_cast<int>(a->pictures.size());
        default: return -1;
    }
}

int xl_tag_list(void *handle, const char *key) {
    auto *a = static_cast<Audio *>(handle);
    if (!a || !key) return -1;
    try {
        a->items.clear();
        const auto &tags = a->tags;
        if (!*key) {
            for (const auto &item : tags) a->items.push_back(item.first.to8Bit(true));
        } else {
            const auto name = utf8(key);
            if (tags.contains(name)) {
                for (const auto &value : tags[name]) a->items.push_back(value.to8Bit(true));
            }
        }
        return static_cast<int>(a->items.size());
    } catch (...) { return -1; }
}

xstrview xl_tag_item(void *handle, int index) {
    auto *a = static_cast<Audio *>(handle);
    if (!a || index < 0 || static_cast<size_t>(index) >= a->items.size()) return {"", 0};
    return view(a->items[index]);
}

int xl_tag_push(void *handle, const char *value, int first) {
    auto *a = static_cast<Audio *>(handle);
    if (!a || !value) return 0;
    try {
        if (first) a->pending.clear();
        a->pending.append(utf8(value));
        return 1;
    } catch (...) { return 0; }
}

int xl_tag_apply(void *handle, const char *key, int remove) {
    auto *a = static_cast<Audio *>(handle);
    if (!a || !key || !*key) return 0;
    try {
        auto name = utf8(key).upper();
        if (remove && !a->tags.contains(name)) return 0;
        a->changed.insert(name);
        if (remove) a->tags.erase(name);
        else a->tags.replace(name, a->pending);
        a->pending.clear();
        return 1;
    } catch (...) { return -1; }
}

int xl_tag_picture(void *handle, int index) {
    auto *a = static_cast<Audio *>(handle);
    if (!a || index < 0 || static_cast<size_t>(index) >= a->pictures.size()) return 0;
    try {
        const auto &p = a->pictures[index];
        a->items.clear();
        for (const char *key : {"mimeType", "description", "pictureType"})
            a->items.push_back(p.value(key).toString().to8Bit(true));
        a->data = p.value("data").toByteVector();
        return 1;
    } catch (...) { return 0; }
}

xbytesview xl_tag_data(void *handle) {
    auto *a = static_cast<Audio *>(handle);
    if (!a || a->data.isEmpty()) return {nullptr, 0};
    const auto &data = a->data;
    return {reinterpret_cast<const unsigned char *>(data.data()), data.size()};
}

int xl_tag_append(void *handle, const char *data, size_t length, const char *mime,
                  const char *description, const char *kind) {
    auto *a = static_cast<Audio *>(handle);
    if (!a || !data || length == 0 || length > std::numeric_limits<unsigned int>::max() ||
        !mime || !description || !kind) return 0;
    try {
        VariantMap image;
        image.insert("data", ByteVector(data, static_cast<unsigned int>(length)));
        image.insert("mimeType", utf8(mime));
        image.insert("description", utf8(description));
        image.insert("pictureType", utf8(kind));
        a->pictures.push_back(image);
        a->pictures_changed = true;
        return 1;
    } catch (...) { return 0; }
}

int xl_tag_erase(void *handle, int index) {
    auto *a = static_cast<Audio *>(handle);
    if (!a || index < 0 || static_cast<size_t>(index) >= a->pictures.size()) return 0;
    try {
        a->pictures.erase(a->pictures.begin() + index);
        a->pictures_changed = true;
        return 1;
    } catch (...) { return 0; }
}

int xl_tag_stage(void *handle, const char *path) {
    auto *a = static_cast<Audio *>(handle);
    if (!a || !path || !*path) return 0;
    try { return a->stage(fs::u8path(path)); }
    catch (...) {
        a->error.clear();
        return 0;
    }
}

xstrview xl_tag_error(void *handle) {
    auto *a = static_cast<Audio *>(handle);
    if (!a || a->error.empty()) {
        static const char message[] = "Cannot stage audio file";
        return {message, sizeof(message) - 1};
    }
    return view(a->error);
}
