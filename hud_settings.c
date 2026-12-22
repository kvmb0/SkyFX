#include "renderer_ui.h"
#include <gl/GL.h>
#include <stdio.h>
#include <string.h>

typedef void (APIENTRY *PFNGLUSEPROGRAMPROC_HUD)(GLuint program);
static PFNGLUSEPROGRAMPROC_HUD p_glUseProgram = NULL;

static void gl_draw_rect(float x, float y, float w, float h, float r, float g, float b, float a) {
    glColor4f(r, g, b, a);
    glBegin(GL_QUADS);
    glVertex2f(x, y);
    glVertex2f(x + w, y);
    glVertex2f(x + w, y + h);
    glVertex2f(x, y + h);
    glEnd();
}

void hud_handle_click(int mouse_x, int mouse_y, int win_w, int win_h, float duration_sec, UiActions *actions) {
    (void)win_h;
    if (!actions || mouse_y > 42) return;

    if (mouse_x >= 10 && mouse_x <= 105) {
        actions->open_midi_requested = true;
    } else if (mouse_x >= 113 && mouse_x <= 203) {
        actions->play_pause_toggled = true;
    } else if (mouse_x >= 211 && mouse_x <= 275) {
        actions->stop_requested = true;
    } else if (mouse_x >= win_w - 125 && mouse_x <= win_w - 10) {
        settings_window_show(!settings_window_is_visible());
    } else if (mouse_x >= 290 && mouse_x <= win_w - 140 && duration_sec > 0.1f) {
        float ratio = (float)(mouse_x - 290) / (float)(win_w - 430);
        if (ratio < 0.0f) ratio = 0.0f;
        if (ratio > 1.0f) ratio = 1.0f;
        actions->seek_requested = true;
        actions->seek_target_sec = ratio * duration_sec;
    }
}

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
) {
    (void)fps; (void)visible_notes; (void)total_notes;
    float w = (float)win_w;
    float h = (float)win_h;

    if (!p_glUseProgram) {
        p_glUseProgram = (PFNGLUSEPROGRAMPROC_HUD)(void *)wglGetProcAddress("glUseProgram");
    }
    if (p_glUseProgram) {
        p_glUseProgram(0);
    }

    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrtho(0.0, w, h, 0.0, -1.0, 1.0);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();

    gl_draw_rect(0.0f, 0.0f, w, 42.0f, 0.08f, 0.10f, 0.14f, 0.92f);
    gl_draw_rect(0.0f, 41.0f, w, 1.0f, 0.537f, 0.812f, 0.941f, 0.55f);

    gl_draw_rect(10.0f, 7.0f, 95.0f, 28.0f, 0.18f, 0.22f, 0.30f, 1.0f);

    if (is_playing) gl_draw_rect(113.0f, 7.0f, 90.0f, 28.0f, 0.537f, 0.812f, 0.941f, 1.0f);
    else gl_draw_rect(113.0f, 7.0f, 90.0f, 28.0f, 0.22f, 0.55f, 0.85f, 1.0f);

    gl_draw_rect(211.0f, 7.0f, 64.0f, 28.0f, 0.24f, 0.18f, 0.22f, 1.0f);

    float track_x = 290.0f;
    float track_w = w - 430.0f;
    if (track_w > 40.0f) {
        gl_draw_rect(track_x, 17.0f, track_w, 8.0f, 0.15f, 0.18f, 0.24f, 1.0f);
        float prog = (duration_sec > 0.01f) ? (current_time / duration_sec) : 0.0f;
        if (prog > 1.0f) prog = 1.0f;
        gl_draw_rect(track_x, 17.0f, track_w * prog, 8.0f, 0.537f, 0.812f, 0.941f, 1.0f);
    }

    if (settings_open) gl_draw_rect(w - 125.0f, 7.0f, 115.0f, 28.0f, 0.537f, 0.812f, 0.941f, 1.0f);
    else gl_draw_rect(w - 125.0f, 7.0f, 115.0f, 28.0f, 0.20f, 0.25f, 0.34f, 1.0f);
}

enum {
    ID_BTN_OPEN_MIDI = 101, ID_BTN_PLAY_PAUSE = 102, ID_BTN_STOP = 103,
    ID_BTN_OPEN_SF2 = 104, ID_BTN_PRERENDER = 105, ID_BTN_EXPORT_MP4 = 106,
    ID_CMB_AUDIO = 201, ID_CMB_WINMM = 202, ID_CMB_RENDER = 203, ID_CMB_BAR = 204,
    ID_CHK_EMBERSX = 301, ID_CHK_3D = 302, ID_CHK_PFA = 303, ID_CHK_GLOW = 304,
    ID_CHK_PARTICLES = 305, ID_CHK_ROUNDED = 306, ID_CHK_SHADOWS = 307,
    ID_SLD_SPEED = 401
};

static HWND g_settings_hwnd = NULL;
static SkyFxConfig *g_ui_cfg = NULL;
static UiActions *g_ui_actions = NULL;
static HBRUSH g_br_bg = NULL;
static HBRUSH g_br_card = NULL;

static void draw_styled_button(const DRAWITEMSTRUCT *dis) {
    HDC hdc = dis->hDC;
    RECT rc = dis->rcItem;
    bool pressed = (dis->itemState & ODS_SELECTED) != 0;
    bool is_primary = (dis->CtlID == ID_BTN_PLAY_PAUSE || dis->CtlID == ID_BTN_EXPORT_MP4);

    COLORREF bg = is_primary
        ? (pressed ? RGB(45, 130, 195) : RGB(85, 185, 245))
        : (pressed ? RGB(38, 43, 56) : RGB(52, 60, 78));
    COLORREF border = is_primary ? RGB(137, 207, 240) : RGB(85, 98, 125);

    HBRUSH br = CreateSolidBrush(bg);
    HPEN pen = CreatePen(PS_SOLID, 1, border);
    HGDIOBJ old_br = SelectObject(hdc, br);
    HGDIOBJ old_pen = SelectObject(hdc, pen);

    RoundRect(hdc, rc.left, rc.top, rc.right, rc.bottom, 8, 8);

    SelectObject(hdc, old_br);
    SelectObject(hdc, old_pen);
    DeleteObject(br);
    DeleteObject(pen);

    char text[128];
    GetWindowTextA(dis->hwndItem, text, sizeof(text));
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, is_primary ? RGB(15, 20, 28) : RGB(238, 242, 250));
    DrawTextA(hdc, text, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

static LRESULT CALLBACK SettingsWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_ERASEBKGND: {
            HDC hdc = (HDC)wParam;
            RECT rc;
            GetClientRect(hwnd, &rc);
            FillRect(hdc, &rc, g_br_bg);

            HPEN pen = CreatePen(PS_SOLID, 1, RGB(58, 68, 88));
            SelectObject(hdc, pen);
            SelectObject(hdc, g_br_card);
            RoundRect(hdc, 12, 48, rc.right - 12, 182, 10, 10);
            RoundRect(hdc, 12, 192, rc.right - 12, 304, 10, 10);
            RoundRect(hdc, 12, 314, rc.right - 12, 526, 10, 10);
            DeleteObject(pen);
            return 1;
        }
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLORBTN: {
            HDC hdc = (HDC)wParam;
            SetTextColor(hdc, RGB(225, 232, 245));
            SetBkMode(hdc, TRANSPARENT);
            return (LRESULT)g_br_card;
        }
        case WM_DRAWITEM: {
            const DRAWITEMSTRUCT *dis = (const DRAWITEMSTRUCT *)lParam;
            if (dis->CtlType == ODT_BUTTON) { draw_styled_button(dis); return TRUE; }
            break;
        }
        case WM_HSCROLL: {
            if (g_ui_cfg && (HWND)lParam == GetDlgItem(hwnd, ID_SLD_SPEED)) {
                int pos = (int)SendDlgItemMessageA(hwnd, ID_SLD_SPEED, 0x0400, 0, 0);
                g_ui_cfg->note_speed = (float)pos;
                char lbl[64];
                snprintf(lbl, sizeof(lbl), "Note Speed: %d px/s", pos);
                SetDlgItemTextA(hwnd, 402, lbl);
            }
            break;
        }
        case WM_COMMAND: {
            int id = LOWORD(wParam);
            int code = HIWORD(wParam);
            if (!g_ui_cfg || !g_ui_actions) break;

            if (code == BN_CLICKED) {
                switch (id) {
                    case ID_BTN_OPEN_MIDI: g_ui_actions->open_midi_requested = true; break;
                    case ID_BTN_PLAY_PAUSE: g_ui_actions->play_pause_toggled = true; break;
                    case ID_BTN_STOP: g_ui_actions->stop_requested = true; break;
                    case ID_BTN_OPEN_SF2: g_ui_actions->open_sf2_requested = true; break;
                    case ID_BTN_PRERENDER: g_ui_actions->prerender_requested = true; break;
                    case ID_BTN_EXPORT_MP4: g_ui_actions->video_export_requested = true; break;
                    case ID_CHK_EMBERSX:
                        g_ui_cfg->embers_x_mode = (SendDlgItemMessageA(hwnd, id, BM_GETCHECK, 0, 0) == BST_CHECKED);
                        if (g_ui_cfg->embers_x_mode) {
                            g_ui_cfg->glow_neon = true; g_ui_cfg->particles = true;
                            g_ui_cfg->rounded_notes = true; g_ui_cfg->pfa_classic = false;
                            SendDlgItemMessageA(hwnd, ID_CHK_GLOW, BM_SETCHECK, BST_CHECKED, 0);
                            SendDlgItemMessageA(hwnd, ID_CHK_PARTICLES, BM_SETCHECK, BST_CHECKED, 0);
                            SendDlgItemMessageA(hwnd, ID_CHK_ROUNDED, BM_SETCHECK, BST_CHECKED, 0);
                            SendDlgItemMessageA(hwnd, ID_CHK_PFA, BM_SETCHECK, BST_UNCHECKED, 0);
                        }
                        break;
                    case ID_CHK_3D: g_ui_cfg->mode_3d = (SendDlgItemMessageA(hwnd, id, BM_GETCHECK, 0, 0) == BST_CHECKED); break;
                    case ID_CHK_PFA: g_ui_cfg->pfa_classic = (SendDlgItemMessageA(hwnd, id, BM_GETCHECK, 0, 0) == BST_CHECKED); break;
                    case ID_CHK_GLOW: g_ui_cfg->glow_neon = (SendDlgItemMessageA(hwnd, id, BM_GETCHECK, 0, 0) == BST_CHECKED); break;
                    case ID_CHK_PARTICLES: g_ui_cfg->particles = (SendDlgItemMessageA(hwnd, id, BM_GETCHECK, 0, 0) == BST_CHECKED); break;
                    case ID_CHK_ROUNDED: g_ui_cfg->rounded_notes = (SendDlgItemMessageA(hwnd, id, BM_GETCHECK, 0, 0) == BST_CHECKED); break;
                    case ID_CHK_SHADOWS: g_ui_cfg->piano_shadows = (SendDlgItemMessageA(hwnd, id, BM_GETCHECK, 0, 0) == BST_CHECKED); break;
                }
            } else if (code == CBN_SELCHANGE) {
                int sel = (int)SendDlgItemMessageA(hwnd, id, CB_GETCURSEL, 0, 0);
                if (id == ID_CMB_AUDIO) g_ui_cfg->audio_backend = (AudioBackend)sel;
                else if (id == ID_CMB_WINMM) g_ui_cfg->winmm_port_index = sel;
                else if (id == ID_CMB_RENDER) g_ui_cfg->render_backend = (RenderBackend)sel;
                else if (id == ID_CMB_BAR) g_ui_cfg->bar_style = (BarStyle)sel;
            }
            break;
        }
        case WM_CLOSE:
            ShowWindow(hwnd, SW_HIDE);
            return 0;
    }
    return DefWindowProcA(hwnd, msg, wParam, lParam);
}

void settings_window_create(HINSTANCE hInstance, HWND parent_hwnd, SkyFxConfig *cfg, const WinMmPortList *ports, UiActions *actions) {
    g_ui_cfg = cfg;
    g_ui_actions = actions;
    g_br_bg = CreateSolidBrush(RGB(18, 21, 28));
    g_br_card = CreateSolidBrush(RGB(28, 33, 44));

    WNDCLASSA wc = {0};
    wc.lpfnWndProc = SettingsWndProc;
    wc.hInstance = hInstance;
    wc.hbrBackground = g_br_bg;
    wc.lpszClassName = "SkyFxDarkStudioWnd";
    RegisterClassA(&wc);

    g_settings_hwnd = CreateWindowExA(
        WS_EX_TOOLWINDOW,
        "SkyFxDarkStudioWnd",
        "Sky FX Settings — Audio, Shaders & FX",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU,
        100, 90, 430, 620,
        parent_hwnd, NULL, hInstance, NULL
    );

    HFONT hFont = CreateFontA(15, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                              OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                              DEFAULT_PITCH | FF_SWISS, "Segoe UI");
    if (!hFont) hFont = (HFONT)GetStockObject(DEFAULT_GUI_FONT);

    #define MAKE_CTRL(cls, txt, style, x, cy, w, h, id) do { \
        HWND hC = CreateWindowA(cls, txt, WS_CHILD | WS_VISIBLE | (style), x, cy, w, h, g_settings_hwnd, (HMENU)(intptr_t)(id), hInstance, NULL); \
        SendMessageA(hC, WM_SETFONT, (WPARAM)hFont, TRUE); \
    } while(0)

    MAKE_CTRL("BUTTON", "Open MIDI...", BS_OWNERDRAW, 12, 10, 125, 30, ID_BTN_OPEN_MIDI);
    MAKE_CTRL("BUTTON", "Play / Pause", BS_OWNERDRAW, 145, 10, 145, 30, ID_BTN_PLAY_PAUSE);
    MAKE_CTRL("BUTTON", "Stop", BS_OWNERDRAW, 298, 10, 104, 30, ID_BTN_STOP);

    MAKE_CTRL("STATIC", "AUDIO ENGINE", 0, 24, 54, 200, 18, 0);
    MAKE_CTRL("STATIC", "Backend:", 0, 24, 78, 110, 20, 0);
    MAKE_CTRL("COMBOBOX", "", CBS_DROPDOWNLIST, 140, 75, 250, 120, ID_CMB_AUDIO);
    SendDlgItemMessageA(g_settings_hwnd, ID_CMB_AUDIO, CB_ADDSTRING, 0, (LPARAM)"KDMAPI (XSynth / OmniMIDI)");
    SendDlgItemMessageA(g_settings_hwnd, ID_CMB_AUDIO, CB_ADDSTRING, 0, (LPARAM)"WinMM (GS Wavetable / OmniMIDI)");
    SendDlgItemMessageA(g_settings_hwnd, ID_CMB_AUDIO, CB_ADDSTRING, 0, (LPARAM)"Pre-Render (Keppy's MIDI Converter)");
    SendDlgItemMessageA(g_settings_hwnd, ID_CMB_AUDIO, CB_SETCURSEL, cfg->audio_backend, 0);

    MAKE_CTRL("STATIC", "WinMM Port:", 0, 24, 110, 110, 20, 0);
    MAKE_CTRL("COMBOBOX", "", CBS_DROPDOWNLIST, 140, 107, 250, 140, ID_CMB_WINMM);
    for (int i = 0; i < ports->port_count; i++) {
        SendDlgItemMessageA(g_settings_hwnd, ID_CMB_WINMM, CB_ADDSTRING, 0, (LPARAM)ports->port_names[i]);
    }
    SendDlgItemMessageA(g_settings_hwnd, ID_CMB_WINMM, CB_SETCURSEL, 0, 0);

    MAKE_CTRL("BUTTON", "Select SF2...", BS_OWNERDRAW, 24, 142, 175, 28, ID_BTN_OPEN_SF2);
    MAKE_CTRL("BUTTON", "KMC Pre-Render", BS_OWNERDRAW, 210, 142, 180, 28, ID_BTN_PRERENDER);

    MAKE_CTRL("STATIC", "RENDERER & TIMELINE", 0, 24, 198, 220, 18, 0);
    MAKE_CTRL("STATIC", "Graphics API:", 0, 24, 222, 110, 20, 0);
    MAKE_CTRL("COMBOBOX", "", CBS_DROPDOWNLIST, 140, 219, 250, 120, ID_CMB_RENDER);
    SendDlgItemMessageA(g_settings_hwnd, ID_CMB_RENDER, CB_ADDSTRING, 0, (LPARAM)"OpenGL 3.3 (GLSL)");
    SendDlgItemMessageA(g_settings_hwnd, ID_CMB_RENDER, CB_ADDSTRING, 0, (LPARAM)"DirectX (HLSL)");
    SendDlgItemMessageA(g_settings_hwnd, ID_CMB_RENDER, CB_ADDSTRING, 0, (LPARAM)"CPU Fast");
    SendDlgItemMessageA(g_settings_hwnd, ID_CMB_RENDER, CB_ADDSTRING, 0, (LPARAM)"PhysX Physics");
    SendDlgItemMessageA(g_settings_hwnd, ID_CMB_RENDER, CB_SETCURSEL, cfg->render_backend, 0);

    MAKE_CTRL("STATIC", "Piano Bar:", 0, 24, 254, 110, 20, 0);
    MAKE_CTRL("COMBOBOX", "", CBS_DROPDOWNLIST, 140, 251, 250, 100, ID_CMB_BAR);
    SendDlgItemMessageA(g_settings_hwnd, ID_CMB_BAR, CB_ADDSTRING, 0, (LPARAM)"Pastel-Blue Solid Bar (#89CFF0)");
    SendDlgItemMessageA(g_settings_hwnd, ID_CMB_BAR, CB_ADDSTRING, 0, (LPARAM)"Low-Height Sine Wave");
    SendDlgItemMessageA(g_settings_hwnd, ID_CMB_BAR, CB_SETCURSEL, cfg->bar_style, 0);

    MAKE_CTRL("STATIC", "Note Speed: 650 px/s", 0, 24, 282, 150, 18, 402);
    MAKE_CTRL("msctls_trackbar32", "", 0x0010, 180, 280, 210, 20, ID_SLD_SPEED);
    SendDlgItemMessageA(g_settings_hwnd, ID_SLD_SPEED, 0x0406, TRUE, MAKELONG(150, 2000));
    SendDlgItemMessageA(g_settings_hwnd, ID_SLD_SPEED, 0x0405, TRUE, (LPARAM)cfg->note_speed);

    MAKE_CTRL("STATIC", "SKY FX & SHADERS", 0, 24, 320, 220, 18, 0);
    int y = 344;
    MAKE_CTRL("BUTTON", "EmbersX Mode (GLSL Port without Vulkan)", BS_AUTOCHECKBOX, 24, y, 360, 22, ID_CHK_EMBERSX); y += 25;
    MAKE_CTRL("BUTTON", "3D Perspective Tilt", BS_AUTOCHECKBOX, 24, y, 360, 22, ID_CHK_3D); y += 25;
    MAKE_CTRL("BUTTON", "Piano From Above Classic Mode", BS_AUTOCHECKBOX, 24, y, 360, 22, ID_CHK_PFA); y += 25;
    MAKE_CTRL("BUTTON", "Glow / Neon Notes Shader", BS_AUTOCHECKBOX, 24, y, 360, 22, ID_CHK_GLOW); y += 25;
    MAKE_CTRL("BUTTON", "EmbersX Shader Particles & Sparks", BS_AUTOCHECKBOX, 24, y, 360, 22, ID_CHK_PARTICLES); y += 25;
    MAKE_CTRL("BUTTON", "Rounded Notes (SDF)", BS_AUTOCHECKBOX, 24, y, 360, 22, ID_CHK_ROUNDED); y += 25;
    MAKE_CTRL("BUTTON", "PFA Shadows on Keys & Bar", BS_AUTOCHECKBOX, 24, y, 360, 22, ID_CHK_SHADOWS);

    SendDlgItemMessageA(g_settings_hwnd, ID_CHK_GLOW, BM_SETCHECK, cfg->glow_neon ? BST_CHECKED : BST_UNCHECKED, 0);
    SendDlgItemMessageA(g_settings_hwnd, ID_CHK_PARTICLES, BM_SETCHECK, cfg->particles ? BST_CHECKED : BST_UNCHECKED, 0);
    SendDlgItemMessageA(g_settings_hwnd, ID_CHK_ROUNDED, BM_SETCHECK, cfg->rounded_notes ? BST_CHECKED : BST_UNCHECKED, 0);
    SendDlgItemMessageA(g_settings_hwnd, ID_CHK_SHADOWS, BM_SETCHECK, cfg->piano_shadows ? BST_CHECKED : BST_UNCHECKED, 0);

    MAKE_CTRL("BUTTON", "Render to Video (FFmpeg MP4 + Audio)", BS_OWNERDRAW, 12, 536, 390, 36, ID_BTN_EXPORT_MP4);
    #undef MAKE_CTRL
}

void settings_window_show(bool show) {
    if (g_settings_hwnd) {
        ShowWindow(g_settings_hwnd, show ? SW_SHOW : SW_HIDE);
        if (show) SetForegroundWindow(g_settings_hwnd);
    }
}

bool settings_window_is_visible(void) {
    return g_settings_hwnd && IsWindowVisible(g_settings_hwnd);
}
