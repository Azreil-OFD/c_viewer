#pragma once

#include <SDL2/SDL.h>
#include <mpv/client.h>
#include <mpv/render_gl.h>

#include <string>
#include <vector>

class BundleReader;

class KioskPlayer {
public:
    explicit KioskPlayer(const std::vector<std::string>& videos);
    explicit KioskPlayer(BundleReader& bundle);
    ~KioskPlayer();

    KioskPlayer(const KioskPlayer&)            = delete;
    KioskPlayer& operator=(const KioskPlayer&) = delete;

    void run();

private:
    std::vector<std::string> videos_;
    BundleReader*            bundle_      = nullptr;

    SDL_Window*         window       = nullptr;
    SDL_GLContext       gl_ctx       = nullptr;
    mpv_handle*         mpv          = nullptr;
    mpv_render_context* mpv_gl       = nullptr;
    SDL_Surface*        raw_qr       = nullptr;
    SDL_Surface*        scaled_qr    = nullptr;
    Uint32              wakeup_event = 0;
    int                 last_w       = 0;
    int                 last_h       = 0;
    bool                running      = false;
    bool                needs_render = true;

    void init_sdl();
    void init_qr();
    void init_mpv();
    void process_event(const SDL_Event& ev);
    void handle_events();
    void update_qr_overlay(int fbo_w, int fbo_h);
    void render_frame();
    void cleanup();
};
