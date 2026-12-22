#ifndef RENDERER_UI_H
#define RENDERER_UI_H

#include "skyfx.h"
#include "audio_engine.h"
#include <windows.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    bool open_midi_requested;
    bool open_sf2_requested;
    bool prerender_requested;
    bool video_export_requested;
    bool play_pause_toggled;
    bool stop_requested;
    bool seek_requested;
    float seek_target_sec;
} UiActions;

bool renderer_gl_init(HWND hwnd, int max_instances);
void renderer_gl_render_frame(
    int width,
    int height,
    const MidiSong *song,
    float current_time,
    float dt,
    const SkyFxConfig *cfg,
    int *out_visible_notes
);
void renderer_gl_shutdown(void);

// Top HUD overlay inside the main OpenGL window (includes Settings button)
void hud_handle_click(int mouse_x, int mouse_y, int win_w, int win_h, float duration_sec, UiActions *actions);
void hud_render(
    int win_w,
    int win_h,
    float current_time,
    float duration_sec,
    float fps,
    int visible_notes,
    uint32_t total_notes,
    bool is_playing,
    bool settings_open
);

bool ffmpeg_export_video(
    HWND hwnd,
    int width,
    int height,
    int fps,
    const MidiSong *song,
    const SkyFxConfig *cfg,
    const char *wav_path,
    const char *out_mp4
);

void settings_window_create(
    HINSTANCE hInstance,
    HWND parent_hwnd,
    SkyFxConfig *cfg,
    const WinMmPortList *ports,
    UiActions *actions
);
void settings_window_show(bool show);
bool settings_window_is_visible(void);

#ifdef __cplusplus
}
#endif

#endif // RENDERER_UI_H
