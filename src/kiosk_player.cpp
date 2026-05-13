#include "kiosk_player.h"

#include "bundle_reader.h"
#include "config.h"
#include "utils.h"

#include <SDL2/SDL_image.h>

#include <cstdio>
#include <filesystem>
#include <string>

static constexpr const char* QR_OVERLAY_ID = "1";
static constexpr const char* QR_PIXEL_FMT  = "bgra";

static void* get_proc_address(void* /*ctx*/, const char* name) {
    return SDL_GL_GetProcAddress(name);
}

template<typename T, typename Deleter>
static void release(T*& ptr, Deleter del) {
    if (ptr) { del(ptr); ptr = nullptr; }
}

KioskPlayer::KioskPlayer(const std::vector<std::string>& videos)
    : videos_(videos) {
    init_sdl();
    init_qr();
    init_mpv();
}

KioskPlayer::KioskPlayer(BundleReader& bundle)
    : bundle_(&bundle) {
    if (bundle.video_count() == 0) die("Bundle contains no videos");
    for (size_t i = 0; i < bundle.video_count(); ++i)
        videos_.push_back(bundle.video_uri(i));
    init_sdl();
    init_qr();
    init_mpv();
}

KioskPlayer::~KioskPlayer() {
    cleanup();
}

void KioskPlayer::run() {
    running = true;
    while (running) {
        handle_events();
        if (running && needs_render)
            render_frame();
    }
}

void KioskPlayer::init_sdl() {
    if (SDL_Init(SDL_INIT_VIDEO) < 0) die(SDL_GetError());

    SDL_SetHint(SDL_HINT_VIDEODRIVER, "wayland,x11");
    SDL_SetHint(SDL_HINT_VIDEO_ALLOW_SCREENSAVER, "0");

    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);

    window = SDL_CreateWindow(
        "c_viewer",
        SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED,
        INITIAL_WIN_W, INITIAL_WIN_H,
        SDL_WINDOW_FULLSCREEN_DESKTOP | SDL_WINDOW_OPENGL | SDL_WINDOW_SHOWN | SDL_WINDOW_ALLOW_HIGHDPI
    );
    if (!window) die(SDL_GetError());

    SDL_ShowCursor(SDL_DISABLE);

    gl_ctx = SDL_GL_CreateContext(window);
    if (!gl_ctx) die(SDL_GetError());

    if (SDL_GL_MakeCurrent(window, gl_ctx) < 0) die(SDL_GetError());
    SDL_GL_SetSwapInterval(1);

    int w, h;
    SDL_GL_GetDrawableSize(window, &w, &h);
    printf("[c_viewer] Initial Framebuffer size: %dx%d\n", w, h);
}

void KioskPlayer::init_qr() {
    if (!(IMG_Init(IMG_INIT_PNG) & IMG_INIT_PNG)) die(IMG_GetError());

    if (bundle_) {
        raw_qr = bundle_->load_qr();
        if (!raw_qr)
            fprintf(stderr, "[c_viewer] WARN: QR not found in bundle\n");
        return;
    }

    if (!std::filesystem::exists(QR_PATH)) {
        fprintf(stderr, "[c_viewer] WARN: '%s' not found — QR overlay disabled\n", QR_PATH);
        return;
    }

    SDL_Surface* tmp = IMG_Load(QR_PATH);
    if (!tmp) {
        fprintf(stderr, "[c_viewer] WARN: Cannot load QR: %s\n", IMG_GetError());
        return;
    }

    raw_qr = SDL_ConvertSurfaceFormat(tmp, SDL_PIXELFORMAT_ARGB8888, 0);
    SDL_FreeSurface(tmp);
    if (!raw_qr) {
        fprintf(stderr, "[c_viewer] WARN: SDL_ConvertSurfaceFormat failed: %s\n", SDL_GetError());
        return;
    }
    SDL_SetSurfaceBlendMode(raw_qr, SDL_BLENDMODE_NONE);
}

void KioskPlayer::init_mpv() {
    mpv = mpv_create();
    if (!mpv) die("Failed to create mpv handle");

    mpv_set_option_string(mpv, "vo",           "libmpv");
    mpv_set_option_string(mpv, "hwdec",        "auto");
    mpv_set_option_string(mpv, "loop-file",     videos_.size() == 1 ? "inf" : "no");
    mpv_set_option_string(mpv, "loop-playlist", videos_.size() == 1 ? "no"  : "inf");
    mpv_set_option_string(mpv, "cache",         "no");
    mpv_set_option_string(mpv, "audio-display", "no");
    mpv_set_option_string(mpv, "osc",           "no");
    mpv_set_option_string(mpv, "osd-level",     "0");
    mpv_set_option_string(mpv, "log-level",     "info");
    mpv_set_option_string(mpv, "terminal",      "yes");
    mpv_set_option_string(mpv, "gpu-context",   "auto");

    if (mpv_initialize(mpv) < 0) {
        mpv_destroy(mpv);
        mpv = nullptr;
        die("mpv_initialize failed");
    }

    if (bundle_)
        bundle_->register_protocol(mpv);

    mpv_opengl_init_params gl_init = {};
    gl_init.get_proc_address = get_proc_address;

    mpv_render_param params[] = {
        { MPV_RENDER_PARAM_API_TYPE,           const_cast<char*>(MPV_RENDER_API_TYPE_OPENGL) },
        { MPV_RENDER_PARAM_OPENGL_INIT_PARAMS, &gl_init },
        { MPV_RENDER_PARAM_INVALID,            nullptr },
    };

    if (mpv_render_context_create(&mpv_gl, mpv, params) < 0) {
        mpv_destroy(mpv);
        mpv = nullptr;
        die("Failed to create mpv render context");
    }

    wakeup_event = SDL_RegisterEvents(1);
    if (wakeup_event == (Uint32)-1) {
        release(mpv_gl, mpv_render_context_free);
        release(mpv,    mpv_destroy);
        die("SDL_RegisterEvents failed: no custom event slots available");
    }

    mpv_render_context_set_update_callback(mpv_gl, [](void* ctx) {
        SDL_Event ev;
        SDL_zero(ev);
        ev.type = *static_cast<Uint32*>(ctx);
        SDL_PushEvent(&ev);
    }, &wakeup_event);

    const char* load_cmd[] = {"loadfile", videos_[0].c_str(), "replace", nullptr};
    mpv_command(mpv, load_cmd);
    for (size_t i = 1; i < videos_.size(); ++i) {
        const char* append_cmd[] = {"loadfile", videos_[i].c_str(), "append", nullptr};
        mpv_command(mpv, append_cmd);
    }
}

void KioskPlayer::process_event(const SDL_Event& ev) {
    if (ev.type == SDL_QUIT) {
        running = false;
        return;
    }
    if (ev.type == SDL_KEYDOWN) {
        if (ev.key.keysym.sym == SDLK_q || ev.key.keysym.sym == SDLK_ESCAPE)
            running = false;
        return;
    }
    if (ev.type == wakeup_event)
        needs_render = true;
}

void KioskPlayer::handle_events() {
    SDL_Event ev;
    if (!SDL_WaitEventTimeout(&ev, EVENT_TIMEOUT_MS)) return;
    do {
        process_event(ev);
    } while (running && SDL_PollEvent(&ev));
}

void KioskPlayer::update_qr_overlay(int fbo_w, int fbo_h) {
    if (!raw_qr) return;
    if (fbo_w == last_w && fbo_h == last_h) return;

    release(scaled_qr, SDL_FreeSurface);

    const int dst_h = static_cast<int>(fbo_h * QR_SCALE);
    const int dst_w = raw_qr->w > 0 ? dst_h * raw_qr->w / raw_qr->h : dst_h;

    scaled_qr = SDL_CreateRGBSurfaceWithFormat(0, dst_w, dst_h, 32, SDL_PIXELFORMAT_ARGB8888);
    if (!scaled_qr) {
        const char* cmd[] = {"overlay-remove", QR_OVERLAY_ID, nullptr};
        mpv_command(mpv, cmd);
        return;
    }

    if (SDL_BlitScaled(raw_qr, nullptr, scaled_qr, nullptr) < 0) {
        fprintf(stderr, "[c_viewer] WARN: QR blit failed: %s\n", SDL_GetError());
        release(scaled_qr, SDL_FreeSurface);
        const char* cmd[] = {"overlay-remove", QR_OVERLAY_ID, nullptr};
        mpv_command(mpv, cmd);
        return;
    }

    last_w = fbo_w;
    last_h = fbo_h;

    const auto pixel_ptr = reinterpret_cast<uintptr_t>(scaled_qr->pixels);
    const std::string addr   = "&" + std::to_string(static_cast<long long>(pixel_ptr));
    const std::string x      = std::to_string(fbo_w - dst_w - QR_MARGIN);
    const std::string y      = std::to_string(QR_MARGIN);
    const std::string w      = std::to_string(dst_w);
    const std::string h      = std::to_string(dst_h);
    const std::string stride = std::to_string(scaled_qr->pitch);

    const char* cmd[] = {
        "overlay-add", QR_OVERLAY_ID,
        x.c_str(), y.c_str(), addr.c_str(), "0", QR_PIXEL_FMT,
        w.c_str(), h.c_str(), stride.c_str(), nullptr
    };
    mpv_command(mpv, cmd);
}

void KioskPlayer::render_frame() {
    needs_render = false;

    mpv_opengl_fbo fbo = {};
    SDL_GL_GetDrawableSize(window, &fbo.w, &fbo.h);

    update_qr_overlay(fbo.w, fbo.h);

    int flip_y = 1;
    mpv_render_param render_params[] = {
        { MPV_RENDER_PARAM_OPENGL_FBO, &fbo },
        { MPV_RENDER_PARAM_FLIP_Y,     &flip_y },
        { MPV_RENDER_PARAM_INVALID,    nullptr },
    };

    mpv_render_context_render(mpv_gl, render_params);
    SDL_GL_SwapWindow(window);
}

void KioskPlayer::cleanup() {
    if (mpv && scaled_qr) {
        const char* cmd[] = {"overlay-remove", QR_OVERLAY_ID, nullptr};
        mpv_command(mpv, cmd);
    }
    release(scaled_qr, SDL_FreeSurface);
    release(raw_qr,    SDL_FreeSurface);
    release(mpv_gl,    mpv_render_context_free);
    release(mpv,       mpv_destroy);

    if (!window) return;
    IMG_Quit();
    if (gl_ctx) { SDL_GL_DeleteContext(gl_ctx); gl_ctx = nullptr; }
    SDL_DestroyWindow(window);
    SDL_Quit();
    window = nullptr;
}
