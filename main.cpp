#include "bundle_reader.h"
#include "config.h"
#include "kiosk_player.h"
#include "utils.h"
#include "video_scanner.h"

#include <cstdio>
#include <filesystem>

int main(int /*argc*/, char* /*argv*/[]) {
    if (std::filesystem::exists("bundle.bin")) {
        BundleReader bundle("bundle.bin");
        KioskPlayer player(bundle);
        player.run();
    } else {
        auto videos = video_scanner::collect(MEDIA_DIR);
        if (videos.empty()) die("No video files found in 'media/' directory");
        printf("[c_viewer] Found %zu video(s)\n", videos.size());
        KioskPlayer player(videos);
        player.run();
    }

    return 0;
}
