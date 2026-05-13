#pragma once

#include <SDL2/SDL.h>
#include <mpv/client.h>
#include <mpv/stream_cb.h>

#include <cstdint>
#include <string>
#include <vector>

class BundleReader {
public:
    explicit BundleReader(const std::string& path);
    ~BundleReader();

    BundleReader(const BundleReader&)            = delete;
    BundleReader& operator=(const BundleReader&) = delete;

    size_t      video_count()             const;
    std::string video_uri(size_t index)   const;
    SDL_Surface* load_qr()               const;
    void         register_protocol(mpv_handle* mpv);

private:
    struct VideoEntry {
        const uint8_t* data;
        uint64_t       size;
        std::string    name;
    };

    struct QrEntry {
        const uint8_t* data = nullptr;
        uint64_t       size = 0;
    };

    void parse();

    int    fd_       = -1;
    void*  mapping_  = nullptr;
    size_t map_size_ = 0;

    std::vector<VideoEntry> videos_;
    QrEntry                 qr_;

    static int open_cb(void* user_data, char* uri, mpv_stream_cb_info* info);
};
