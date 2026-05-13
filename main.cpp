/**
 * c_viewer - Kiosk video player with QR overlay
 * Target: Raspberry Pi Zero 2 W (ARM64, ~500MB RAM)
 * Stack: libmpv (HW-accelerated video) + SDL2 (QR overlay)
 */

#include <SDL2/SDL.h>
#include <SDL2/SDL_image.h>
#include <mpv/client.h>
#include <mpv/render_gl.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <vector>

namespace fs = std::filesystem;

// ── Config ────────────────────────────────────────────────────────────────────
static constexpr const char* MEDIA_DIR    = "media";
static constexpr const char* QR_PATH      = "qr.png";
static constexpr int         QR_MARGIN    = 20;   // px from screen edge
static constexpr float       QR_SCALE     = 0.20f; // QR = 20% of screen height

// ── Helpers ───────────────────────────────────────────────────────────────────
static void die(const char* msg) {
    fprintf(stderr, "[c_viewer] FATAL: %s\n", msg);
    exit(1);
}

// Collect all video files from MEDIA_DIR (sorted)
static std::vector<std::string> collect_videos(const std::string& dir) {
    static const std::vector<std::string> EXTS = {
        ".mp4", ".mkv", ".avi", ".mov", ".webm", ".ts", ".m4v"
    };
    std::vector<std::string> files;
    if (!fs::exists(dir)) {
        fprintf(stderr, "[c_viewer] WARN: media directory '%s' not found\n", dir.c_str());
        return files;
    }
    for (const auto& entry : fs::directory_iterator(dir)) {
        if (!entry.is_regular_file()) continue;
        std::string ext = entry.path().extension().string();
        // lowercase extension
        for (auto& c : ext) c = (char)tolower((unsigned char)c);
        for (const auto& e : EXTS) {
            if (ext == e) { files.push_back(entry.path().string()); break; }
        }
    }
    std::sort(files.begin(), files.end());
    return files;
}

// mpv OpenGL proc-address lookup via SDL/GL
static void* get_proc_address(void* /*ctx*/, const char* name) {
    return (void*)SDL_GL_GetProcAddress(name);
}

// ── Main ──────────────────────────────────────────────────────────────────────
int main(int /*argc*/, char* /*argv*/[]) {

    // 1. Collect videos
    auto videos = collect_videos(MEDIA_DIR);
    if (videos.empty()) die("No video files found in 'media/' directory");

    printf("[c_viewer] Found %zu video(s)\n", videos.size());

    // 2. SDL2 init
    if (SDL_Init(SDL_INIT_VIDEO) < 0)
        die(SDL_GetError());

    // Wayland / X11 kiosk: request fullscreen desktop
    SDL_SetHint(SDL_HINT_VIDEODRIVER, "wayland,x11");
    SDL_SetHint(SDL_HINT_VIDEO_ALLOW_SCREENSAVER, "0");

    // OpenGL ES 2 (VideoCore on RPi)
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);

    SDL_Window* window = SDL_CreateWindow(
        "c_viewer",
        SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED,
        1920, 1080, // initial size is required for Wayland before fullscreen maps
        SDL_WINDOW_FULLSCREEN_DESKTOP | SDL_WINDOW_OPENGL | SDL_WINDOW_SHOWN | SDL_WINDOW_ALLOW_HIGHDPI
    );
    if (!window) die(SDL_GetError());

    SDL_ShowCursor(SDL_DISABLE);

    SDL_GLContext gl_ctx = SDL_GL_CreateContext(window);
    if (!gl_ctx) die(SDL_GetError());
    SDL_GL_MakeCurrent(window, gl_ctx);
    SDL_GL_SetSwapInterval(1); // vsync

    int screen_w = 0, screen_h = 0;
    SDL_GL_GetDrawableSize(window, &screen_w, &screen_h);
    printf("[c_viewer] Framebuffer size: %dx%d\n", screen_w, screen_h);

    // 3. SDL_image init (for QR)
    if (!(IMG_Init(IMG_INIT_PNG) & IMG_INIT_PNG))
        die(IMG_GetError());

    // Load QR texture via SDL_image → SDL_Texture (rendered via software renderer
    // on a separate surface that we blit each frame using SDL's 2D renderer)
    // We use a 2D SDL_Renderer layered on top of OpenGL for the overlay.
    // Strategy: mpv renders to GL, then we use SDL_Renderer (in the same window)
    // to blit the QR surface. SDL supports this via SDL_RenderClear with
    // SDL_BLENDMODE_NONE but we need a software approach since OpenGL is active.
    //
    // Simplest correct approach for RPi:
    //   mpv renders video → we read nothing → just blit QR as SDL2 texture
    //   using a SDL_Renderer created *after* the OpenGL context, which on
    //   SDL2 maps to the same surface.
    //
    // Actually the cleanest: let mpv use VO=libmpv opengl render API, which
    // renders into our GL framebuffer. After each mpv frame we draw the QR
    // as a GL textured quad. But for simplicity, we use a software overlay:
    //
    // We keep it simple: SDL_CreateRenderer on the same window (it wraps GL),
    // then each frame: mpv_render → SDL_RenderCopy(qr) → SDL_RenderPresent.
    // This works because SDL2 renderer on an OpenGL window just uses glBlitFramebuffer.

    // 4. mpv setup
    mpv_handle* mpv = mpv_create();
    if (!mpv) die("Failed to create mpv handle");

    // MPV options tuned for RPi Zero 2 W
    mpv_set_option_string(mpv, "vo",              "libmpv");
    mpv_set_option_string(mpv, "hwdec",           "auto");
    if (videos.size() == 1) {
        mpv_set_option_string(mpv, "loop-file", "inf");
    } else {
        mpv_set_option_string(mpv, "loop-playlist", "inf");
    }
    mpv_set_option_string(mpv, "cache",           "no");
    mpv_set_option_string(mpv, "audio-display",   "no");
    mpv_set_option_string(mpv, "osc",             "no");
    mpv_set_option_string(mpv, "osd-level",       "0");
    mpv_set_option_string(mpv, "log-level",       "info");
    mpv_set_option_string(mpv, "terminal",        "yes");
    mpv_set_option_string(mpv, "gpu-context",     "auto");

    if (mpv_initialize(mpv) < 0)
        die("mpv_initialize failed");

    // 5. mpv OpenGL render context
    mpv_opengl_init_params gl_init = {};
    gl_init.get_proc_address        = get_proc_address;
    gl_init.get_proc_address_ctx    = nullptr;

    mpv_render_param params[] = {
        { MPV_RENDER_PARAM_API_TYPE,           (void*)MPV_RENDER_API_TYPE_OPENGL },
        { MPV_RENDER_PARAM_OPENGL_INIT_PARAMS, &gl_init },
        { MPV_RENDER_PARAM_INVALID,            nullptr  },
    };

    mpv_render_context* mpv_gl = nullptr;
    if (mpv_render_context_create(&mpv_gl, mpv, params) < 0)
        die("Failed to create mpv render context");

    // Wakeup callback: set a custom SDL event so we can render on demand
    Uint32 wakeup_event = SDL_RegisterEvents(1);
    mpv_render_context_set_update_callback(
        mpv_gl,
        [](void* ctx) {
            SDL_Event ev;
            SDL_zero(ev);
            ev.type = *(Uint32*)ctx;
            SDL_PushEvent(&ev);
        },
        &wakeup_event
    );

    // 6. Queue all videos as a playlist
    {
        const char* cmd[] = {"loadlist", nullptr, "replace", nullptr};
        // No direct loadlist from array; load first then append rest
        const char* load_cmd[] = {"loadfile", videos[0].c_str(), "replace", nullptr};
        mpv_command(mpv, load_cmd);
        for (size_t i = 1; i < videos.size(); ++i) {
            const char* append_cmd[] = {"loadfile", videos[i].c_str(), "append", nullptr};
            mpv_command(mpv, append_cmd);
        }
        (void)cmd; // unused
    }

    // 7. Load raw QR surface
    SDL_Surface* raw_qr = nullptr;
    if (fs::exists(QR_PATH)) {
        SDL_Surface* tmp = IMG_Load(QR_PATH);
        if (tmp) {
            raw_qr = SDL_ConvertSurfaceFormat(tmp, SDL_PIXELFORMAT_ARGB8888, 0);
            SDL_FreeSurface(tmp);
            if (raw_qr) {
                SDL_SetSurfaceBlendMode(raw_qr, SDL_BLENDMODE_NONE);
            }
        } else {
            fprintf(stderr, "[c_viewer] WARN: Cannot load QR: %s\n", IMG_GetError());
        }
    } else {
        fprintf(stderr, "[c_viewer] WARN: '%s' not found — QR overlay disabled\n", QR_PATH);
    }

    // 8. Main loop
    bool running = true;
    bool needs_render = true;
    int last_w = 0, last_h = 0;
    SDL_Surface* scaled_qr = nullptr;

    while (running) {
        SDL_Event ev;
        if (SDL_WaitEventTimeout(&ev, 16)) {
            do {
                if (ev.type == SDL_QUIT) { running = false; break; }
                if (ev.type == SDL_KEYDOWN) {
                    if (ev.key.keysym.sym == SDLK_q ||
                        ev.key.keysym.sym == SDLK_ESCAPE) {
                        running = false; break;
                    }
                }
                if (ev.type == wakeup_event) {
                    needs_render = true;
                }
            } while (SDL_PollEvent(&ev));
        }

        if (!running) break;

        if (needs_render) {
            needs_render = false;

            // mpv renders video into the default framebuffer (FBO 0)
            int flip_y = 1;
            mpv_opengl_fbo fbo = {};
            fbo.fbo      = 0;
            SDL_GL_GetDrawableSize(window, &fbo.w, &fbo.h);
            fbo.internal_format = 0;

            // Update QR overlay if resolution changed
            if (raw_qr && (fbo.w != last_w || fbo.h != last_h)) {
                last_w = fbo.w;
                last_h = fbo.h;
                
                if (scaled_qr) SDL_FreeSurface(scaled_qr);
                
                int dst_h = (int)(fbo.h * QR_SCALE);
                int dst_w = (raw_qr->w > 0) ? (dst_h * raw_qr->w / raw_qr->h) : dst_h;
                
                scaled_qr = SDL_CreateRGBSurfaceWithFormat(0, dst_w, dst_h, 32, SDL_PIXELFORMAT_ARGB8888);
                if (scaled_qr) {
                    SDL_BlitScaled(raw_qr, nullptr, scaled_qr, nullptr);
                    
                    char addr[64];
                    snprintf(addr, sizeof(addr), "&%p", scaled_qr->pixels);
                    
                    int x = fbo.w - dst_w - QR_MARGIN;
                    int y = QR_MARGIN;
                    
                    char str_x[16], str_y[16], str_w[16], str_h[16], str_stride[16];
                    snprintf(str_x, sizeof(str_x), "%d", x);
                    snprintf(str_y, sizeof(str_y), "%d", y);
                    snprintf(str_w, sizeof(str_w), "%d", dst_w);
                    snprintf(str_h, sizeof(str_h), "%d", dst_h);
                    snprintf(str_stride, sizeof(str_stride), "%d", scaled_qr->pitch);
                    
                    const char* cmd[] = {
                        "overlay-add", "1", str_x, str_y, addr, "0", "bgra", str_w, str_h, str_stride, nullptr
                    };
                    mpv_command(mpv, cmd);
                }
            }

            mpv_render_param render_params[] = {
                { MPV_RENDER_PARAM_OPENGL_FBO, &fbo },
                { MPV_RENDER_PARAM_FLIP_Y,     &flip_y },
                { MPV_RENDER_PARAM_INVALID,    nullptr },
            };
            mpv_render_context_render(mpv_gl, render_params);

            SDL_GL_SwapWindow(window);
        }
    }

    // 9. Cleanup
    if (scaled_qr) SDL_FreeSurface(scaled_qr);
    if (raw_qr) SDL_FreeSurface(raw_qr);
    mpv_render_context_free(mpv_gl);
    mpv_destroy(mpv);
    IMG_Quit();
    SDL_GL_DeleteContext(gl_ctx);
    SDL_DestroyWindow(window);
    SDL_Quit();

    return 0;
}
