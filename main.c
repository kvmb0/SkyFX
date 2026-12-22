#include "skyfx.h"
#include "audio_engine.h"
#include "renderer_ui.h"
#include <commdlg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef HGLRC (WINAPI *PFNWGLCREATECONTEXTATTRIBSARBPROC)(HDC hDC, HGLRC hShareContext, const int *attribList);
typedef BOOL (WINAPI *PFNWGLSWAPINTERVALEXTPROC)(int interval);

#define WGL_CONTEXT_MAJOR_VERSION_ARB 0x2091
#define WGL_CONTEXT_MINOR_VERSION_ARB 0x2092
#define WGL_CONTEXT_PROFILE_MASK_ARB  0x9126
#define WGL_CONTEXT_CORE_PROFILE_BIT_ARB 0x00000001

static SkyFxConfig g_cfg;
static MidiSong g_song;
static WinMmPortList g_ports;
static UiActions g_actions;

static bool g_is_playing = false;
static float g_current_time = 0.0f;
static int g_win_w = 1280;
static int g_win_h = 720;
static int g_visible_notes = 0;
static float g_fps_smooth = 60.0f;

static bool open_file_dialog(HWND owner, const char *filter, char *out_path, size_t max_len) {
    OPENFILENAMEA ofn;
    memset(&ofn, 0, sizeof(ofn));
    out_path[0] = '\0';
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = owner;
    ofn.lpstrFilter = filter;
    ofn.lpstrFile = out_path;
    ofn.nMaxFile = (DWORD)max_len;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    return GetOpenFileNameA(&ofn) != FALSE;
}

static void load_selected_midi(HWND hwnd, const char *path) {
    g_is_playing = false;
    audio_engine_all_notes_off();
    midi_song_free(&g_song);

    if (midi_song_load(&g_song, path)) {
        strncpy(g_cfg.midi_path, path, sizeof(g_cfg.midi_path) - 1);
        g_current_time = 0.0f;
        audio_engine_seek(&g_song, 0.0f, false, &g_cfg);

        char title[512];
        snprintf(title, sizeof(title), "Sky FX — %s (%u notes)", path, g_song.total_notes);
        SetWindowTextA(hwnd, title);
    } else {
        MessageBoxA(hwnd, "Failed to parse MIDI file.", "Sky FX Error", MB_ICONERROR);
    }
}

static LRESULT CALLBACK MainWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_SIZE:
            g_win_w = LOWORD(lParam);
            g_win_h = HIWORD(lParam);
            return 0;

        case WM_LBUTTONDOWN: {
            int mx = (int)(short)LOWORD(lParam);
            int my = (int)(short)HIWORD(lParam);
            hud_handle_click(mx, my, g_win_w, g_win_h, g_song.duration_sec, &g_actions);
            return 0;
        }

        case WM_KEYDOWN:
            if (wParam == VK_SPACE) {
                g_actions.play_pause_toggled = true;
            } else if (wParam == VK_TAB) {
                settings_window_show(!settings_window_is_visible());
            } else if (wParam == VK_LEFT) {
                g_actions.seek_requested = true;
                g_actions.seek_target_sec = (g_current_time - 5.0f > 0.0f) ? (g_current_time - 5.0f) : 0.0f;
            } else if (wParam == VK_RIGHT) {
                g_actions.seek_requested = true;
                g_actions.seek_target_sec = g_current_time + 5.0f;
            }
            return 0;

        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcA(hwnd, msg, wParam, lParam);
}

static void init_default_config(void) {
    memset(&g_cfg, 0, sizeof(g_cfg));
    g_cfg.audio_backend = AUDIO_KDMAPI_XSYNTH;
    g_cfg.winmm_port_index = 0;
    g_cfg.render_backend = RENDER_OPENGL;
    g_cfg.bar_style = BAR_PASTEL_BLUE;

    g_cfg.embers_x_mode = false;
    g_cfg.mode_3d = false;
    g_cfg.pfa_classic = false;
    g_cfg.glow_neon = true;
    g_cfg.particles = true;
    g_cfg.rounded_notes = true;
    g_cfg.piano_shadows = true;

    g_cfg.note_speed = 650.0f;
    g_cfg.min_note_pixel_height = 1.0f;
    g_cfg.max_instances_per_frame = 250000;

    g_cfg.export_width = 1280;
    g_cfg.export_height = 720;
    g_cfg.export_fps = 60;
    strcpy(g_cfg.export_path, "skyfx_output.mp4");
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow) {
    (void)hPrevInstance;
    (void)lpCmdLine;

    init_default_config();
    memset(&g_song, 0, sizeof(g_song));
    memset(&g_actions, 0, sizeof(g_actions));

    WNDCLASSA wc = {0};
    wc.style = CS_OWNDC;
    wc.lpfnWndProc = MainWndProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.lpszClassName = "SkyFxMainWindow";
    RegisterClassA(&wc);

    HWND hwnd = CreateWindowExA(
        0,
        "SkyFxMainWindow",
        "Sky FX — Black MIDI Visualizer [Space: Play | Tab: Settings]",
        WS_OVERLAPPEDWINDOW | WS_VISIBLE,
        CW_USEDEFAULT, CW_USEDEFAULT, g_win_w, g_win_h,
        NULL, NULL, hInstance, NULL
    );

    HDC hdc = GetDC(hwnd);
    PIXELFORMATDESCRIPTOR pfd = {0};
    pfd.nSize = sizeof(pfd);
    pfd.nVersion = 1;
    pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    pfd.iPixelType = PFD_TYPE_RGBA;
    pfd.cColorBits = 32;
    pfd.cDepthBits = 24;
    int pf = ChoosePixelFormat(hdc, &pfd);
    SetPixelFormat(hdc, pf, &pfd);

    HGLRC temp_rc = wglCreateContext(hdc);
    wglMakeCurrent(hdc, temp_rc);

    PFNWGLCREATECONTEXTATTRIBSARBPROC wglCreateContextAttribsARB =
        (PFNWGLCREATECONTEXTATTRIBSARBPROC)(void *)wglGetProcAddress("wglCreateContextAttribsARB");
    PFNWGLSWAPINTERVALEXTPROC wglSwapIntervalEXT =
        (PFNWGLSWAPINTERVALEXTPROC)(void *)wglGetProcAddress("wglSwapIntervalEXT");

    HGLRC gl_rc = temp_rc;
    if (wglCreateContextAttribsARB) {
        int attribs[] = {
            WGL_CONTEXT_MAJOR_VERSION_ARB, 3,
            WGL_CONTEXT_MINOR_VERSION_ARB, 3,
            WGL_CONTEXT_PROFILE_MASK_ARB, WGL_CONTEXT_CORE_PROFILE_BIT_ARB,
            0
        };
        HGLRC core_rc = wglCreateContextAttribsARB(hdc, 0, attribs);
        if (core_rc) {
            wglMakeCurrent(NULL, NULL);
            wglDeleteContext(temp_rc);
            wglMakeCurrent(hdc, core_rc);
            gl_rc = core_rc;
        }
    }
    if (wglSwapIntervalEXT) {
        wglSwapIntervalEXT(0);
    }

    if (!renderer_gl_init(hwnd, g_cfg.max_instances_per_frame)) {
        MessageBoxA(hwnd, "OpenGL 3.3 initialization failed!", "Sky FX", MB_ICONERROR);
        return 1;
    }

    audio_engine_scan_winmm(&g_ports);
    audio_engine_init(&g_cfg);
    settings_window_create(hInstance, hwnd, &g_cfg, &g_ports, &g_actions);

    ShowWindow(hwnd, nCmdShow);

    LARGE_INTEGER freq, prev_cnt, cur_cnt;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&prev_cnt);

    MSG msg;
    bool running = true;
    while (running) {
        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                running = false;
                break;
            }
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }
        if (!running) break;

        if (g_actions.open_midi_requested) {
            g_actions.open_midi_requested = false;
            char path[512];
            if (open_file_dialog(hwnd, "MIDI Files (*.mid;*.midi)\0*.mid;*.midi\0All Files\0*.*\0", path, sizeof(path))) {
                load_selected_midi(hwnd, path);
            }
        }
        if (g_actions.open_sf2_requested) {
            g_actions.open_sf2_requested = false;
            char sf2[512];
            if (open_file_dialog(hwnd, "SoundFont (*.sf2)\0*.sf2\0All Files\0*.*\0", sf2, sizeof(sf2))) {
                strncpy(g_cfg.sf2_path, sf2, sizeof(g_cfg.sf2_path) - 1);
                audio_engine_apply_backend(&g_cfg);
            }
        }
        if (g_actions.play_pause_toggled) {
            g_actions.play_pause_toggled = false;
            g_is_playing = !g_is_playing;
            if (g_is_playing) {
                audio_engine_seek(&g_song, g_current_time, true, &g_cfg);
            } else {
                audio_engine_all_notes_off();
            }
        }
        if (g_actions.stop_requested) {
            g_actions.stop_requested = false;
            g_is_playing = false;
            g_current_time = 0.0f;
            audio_engine_seek(&g_song, 0.0f, false, &g_cfg);
        }
        if (g_actions.seek_requested) {
            g_actions.seek_requested = false;
            g_current_time = g_actions.seek_target_sec;
            audio_engine_seek(&g_song, g_current_time, g_is_playing, &g_cfg);
        }
        if (g_actions.prerender_requested) {
            g_actions.prerender_requested = false;
            SetWindowTextA(hwnd, "Sky FX — Running Hybrid Pre-Render...");
            if (audio_engine_run_hybrid_prerender(&g_song, &g_cfg, "skyfx_hybrid_prerender.wav")) {
                SetWindowTextA(hwnd, "Sky FX — Hybrid Pre-Render Complete!");
            } else {
                MessageBoxA(hwnd, "Pre-Render failed. Check bass.dll/bassmidi.dll or xsynth-render.exe.", "Sky FX", MB_ICONWARNING);
            }
        }
        if (g_actions.video_export_requested) {
            g_actions.video_export_requested = false;
            g_is_playing = false;
            audio_engine_all_notes_off();
            SetWindowTextA(hwnd, "Sky FX — Exporting Video via FFmpeg...");
            audio_engine_run_hybrid_prerender(&g_song, &g_cfg, "skyfx_export_audio.wav");
            if (ffmpeg_export_video(hwnd, g_cfg.export_width, g_cfg.export_height, g_cfg.export_fps, &g_song, &g_cfg, "skyfx_export_audio.wav", g_cfg.export_path)) {
                SetWindowTextA(hwnd, "Sky FX — Video Export Finished!");
            } else {
                MessageBoxA(hwnd, "FFmpeg export failed. Ensure ffmpeg.exe is in PATH.", "Sky FX", MB_ICONERROR);
            }
        }

        QueryPerformanceCounter(&cur_cnt);
        float dt = (float)(cur_cnt.QuadPart - prev_cnt.QuadPart) / (float)freq.QuadPart;
        prev_cnt = cur_cnt;
        if (dt > 0.1f) dt = 0.1f;
        if (dt > 0.0001f) {
            g_fps_smooth = g_fps_smooth * 0.92f + (1.0f / dt) * 0.08f;
        }

        if (g_is_playing) {
            g_current_time += dt;
            audio_engine_update(&g_song, g_current_time, true, &g_cfg);
            if (g_current_time >= g_song.duration_sec && g_song.duration_sec > 0.0f) {
                g_is_playing = false;
                audio_engine_all_notes_off();
            }
        }

        renderer_gl_render_frame(g_win_w, g_win_h, &g_song, g_current_time, dt, &g_cfg, &g_visible_notes);
        hud_render(
            g_win_w, g_win_h, g_current_time, g_song.duration_sec,
            g_fps_smooth, g_visible_notes, g_song.total_notes,
            g_is_playing, settings_window_is_visible()
        );

        SwapBuffers(hdc);
    }

    audio_engine_shutdown();
    renderer_gl_shutdown();
    midi_song_free(&g_song);
    wglMakeCurrent(NULL, NULL);
    wglDeleteContext(gl_rc);
    ReleaseDC(hwnd, hdc);
    return 0;
}
