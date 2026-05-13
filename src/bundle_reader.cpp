#include "bundle_reader.h"

#include "bundle.h"
#include "utils.h"

#include <SDL2/SDL_image.h>
#include <mpv/stream_cb.h>

#include <algorithm>
#include <cstring>
#include <string_view>

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

namespace {

struct StreamCtx {
    const uint8_t* data;
    uint64_t       size;
    uint64_t       pos = 0;
};

int64_t stream_read(void* cookie, char* buf, uint64_t nbytes) {
    auto* ctx = static_cast<StreamCtx*>(cookie);
    const uint64_t available = ctx->size - ctx->pos;
    const uint64_t to_read   = std::min(nbytes, available);
    if (to_read == 0) return 0;
    memcpy(buf, ctx->data + ctx->pos, to_read);
    ctx->pos += to_read;
    return static_cast<int64_t>(to_read);
}

int64_t stream_seek(void* cookie, int64_t offset) {
    auto* ctx = static_cast<StreamCtx*>(cookie);
    if (offset < 0 || static_cast<uint64_t>(offset) > ctx->size)
        return MPV_ERROR_GENERIC;
    ctx->pos = static_cast<uint64_t>(offset);
    return static_cast<int64_t>(ctx->pos);
}

int64_t stream_size(void* cookie) {
    return static_cast<int64_t>(static_cast<StreamCtx*>(cookie)->size);
}

void stream_close(void* cookie) {
    delete static_cast<StreamCtx*>(cookie);
}

} // namespace

BundleReader::BundleReader(const std::string& path) {
    fd_ = open(path.c_str(), O_RDONLY);
    if (fd_ < 0) die(("Cannot open bundle: " + path).c_str());

    struct stat st;
    if (fstat(fd_, &st) < 0) die("bundle: fstat failed");

    map_size_ = static_cast<size_t>(st.st_size);
    mapping_  = mmap(nullptr, map_size_, PROT_READ, MAP_PRIVATE, fd_, 0);
    if (mapping_ == MAP_FAILED) {
        mapping_ = nullptr;
        die("bundle: mmap failed");
    }

    parse();
}

BundleReader::~BundleReader() {
    if (mapping_) { munmap(mapping_, map_size_); mapping_ = nullptr; }
    if (fd_ >= 0) { close(fd_);                 fd_      = -1;      }
}

size_t BundleReader::video_count() const {
    return videos_.size();
}

std::string BundleReader::video_uri(size_t index) const {
    return "cvbin://" + std::to_string(index);
}

SDL_Surface* BundleReader::load_qr() const {
    if (!qr_.data) return nullptr;

    SDL_RWops* rw = SDL_RWFromMem(
        const_cast<void*>(static_cast<const void*>(qr_.data)),
        static_cast<int>(qr_.size)
    );
    if (!rw) return nullptr;

    SDL_Surface* tmp = IMG_Load_RW(rw, 1);
    if (!tmp) return nullptr;

    SDL_Surface* result = SDL_ConvertSurfaceFormat(tmp, SDL_PIXELFORMAT_ARGB8888, 0);
    SDL_FreeSurface(tmp);
    return result;
}

void BundleReader::register_protocol(mpv_handle* mpv) {
    mpv_stream_cb_add_ro(mpv, "cvbin", this, &BundleReader::open_cb);
}

void BundleReader::parse() {
    if (map_size_ < sizeof(bundle::Header)) die("Bundle too small");

    const auto* hdr = static_cast<const bundle::Header*>(mapping_);

    if (memcmp(hdr->magic, bundle::MAGIC, 4) != 0) die("Bundle: invalid magic");
    if (hdr->version != bundle::VERSION)            die("Bundle: unsupported version");

    const size_t table_end = sizeof(bundle::Header)
                           + sizeof(bundle::Entry) * hdr->entry_count;
    if (table_end > map_size_) die("Bundle: entry table exceeds file size");

    const auto* entries = reinterpret_cast<const bundle::Entry*>(
        static_cast<const uint8_t*>(mapping_) + sizeof(bundle::Header)
    );

    for (uint32_t i = 0; i < hdr->entry_count; ++i) {
        const auto& e = entries[i];
        if (e.offset + e.size > map_size_) die("Bundle: entry data out of bounds");

        const uint8_t* data = static_cast<const uint8_t*>(mapping_) + e.offset;

        if (e.type == static_cast<uint8_t>(bundle::EntryType::Video)) {
            std::string name(e.name, strnlen(e.name, sizeof(e.name)));
            videos_.push_back({data, e.size, std::move(name)});
        } else if (e.type == static_cast<uint8_t>(bundle::EntryType::Qr)) {
            if (!qr_.data) qr_ = {data, e.size};
        }
    }

    std::sort(videos_.begin(), videos_.end(),
        [](const VideoEntry& a, const VideoEntry& b) { return a.name < b.name; });
}

int BundleReader::open_cb(void* user_data, char* uri, mpv_stream_cb_info* info) {
    auto* reader = static_cast<BundleReader*>(user_data);

    const std::string_view sv(uri);
    const std::string_view prefix = "cvbin://";
    if (sv.substr(0, prefix.size()) != prefix) return MPV_ERROR_LOADING_FAILED;

    size_t index;
    try {
        index = std::stoul(std::string(sv.substr(prefix.size())));
    } catch (...) {
        return MPV_ERROR_LOADING_FAILED;
    }

    if (index >= reader->videos_.size()) return MPV_ERROR_LOADING_FAILED;

    const auto& entry = reader->videos_[index];
    auto* ctx = new StreamCtx{entry.data, entry.size};

    info->cookie   = ctx;
    info->read_fn  = stream_read;
    info->seek_fn  = stream_seek;
    info->size_fn  = stream_size;
    info->close_fn = stream_close;

    return 0;
}
