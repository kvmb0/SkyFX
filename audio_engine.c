#include "audio_engine.h"
#include <mmsystem.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

// KDMAPI function signatures (OmniMIDI / XSynth KDMAPI)
typedef BOOL (WINAPI *PFN_InitializeKDMAPIStream)(void);
typedef BOOL (WINAPI *PFN_TerminateKDMAPIStream)(void);
typedef VOID (WINAPI *PFN_ResetKDMAPIStream)(void);
typedef UINT (WINAPI *PFN_SendDirectData)(DWORD dwMsg);

static HMODULE g_kdmapi_dll = NULL;
static PFN_InitializeKDMAPIStream pInitializeKDMAPIStream = NULL;
static PFN_TerminateKDMAPIStream pTerminateKDMAPIStream = NULL;
static PFN_ResetKDMAPIStream pResetKDMAPIStream = NULL;
static PFN_SendDirectData pSendDirectData = NULL;
static bool g_kdmapi_active = false;

// WinMM handle
static HMIDIOUT g_hMidiOut = NULL;
static uint32_t g_event_cursor = 0;

// Pre-render WAV playback via MCI (instant seeking to exact millisecond)
static bool g_prerender_ready = false;
static bool g_mci_opened = false;
static char g_prerender_file[512] = "skyfx_kmc_prerender.wav";

// BASS / BASSMIDI dynamic signatures (core engine used by Keppy's MIDI Converter)
typedef DWORD (WINAPI *PFN_BASS_Init)(int device, DWORD freq, DWORD flags, HWND win, const void *dsguid);
typedef BOOL  (WINAPI *PFN_BASS_Free)(void);
typedef DWORD (WINAPI *PFN_BASS_MIDI_StreamCreateFile)(BOOL mem, const void *file, uint64_t offset, uint64_t length, DWORD flags, DWORD freq);
typedef DWORD (WINAPI *PFN_BASS_MIDI_FontInit)(const void *file, DWORD flags);
typedef BOOL  (WINAPI *PFN_BASS_MIDI_StreamSetFonts)(DWORD handle, const void *fonts, DWORD count);
typedef BOOL  (WINAPI *PFN_BASS_MIDI_FontFree)(DWORD handle);
typedef DWORD (WINAPI *PFN_BASS_ChannelGetData)(DWORD handle, void *buffer, DWORD length);
typedef BOOL  (WINAPI *PFN_BASS_StreamFree)(DWORD handle);

typedef struct {
    DWORD font;
    int preset;
    int bank;
} BASS_MIDI_FONT;

void audio_engine_scan_winmm(WinMmPortList *out_list) {
    memset(out_list, 0, sizeof(*out_list));
    UINT num = midiOutGetNumDevs();
    if (num > 32) num = 32;
    out_list->port_count = (int)num;
    for (UINT i = 0; i < num; i++) {
        MIDIOUTCAPSA caps;
        if (midiOutGetDevCapsA(i, &caps, sizeof(caps)) == MMSYSERR_NOERROR) {
            strncpy(out_list->port_names[i], caps.szPname, 127);
            out_list->port_names[i][127] = '\0';
        } else {
            snprintf(out_list->port_names[i], 128, "WinMM Device %u", i);
        }
    }
}

static void mci_close_prerender(void) {
    if (g_mci_opened) {
        mciSendStringA("stop skyfx_pre", NULL, 0, NULL);
        mciSendStringA("close skyfx_pre", NULL, 0, NULL);
        g_mci_opened = false;
    }
}

static void close_backends(void) {
    audio_engine_all_notes_off();
    mci_close_prerender();
    if (g_kdmapi_active && pTerminateKDMAPIStream) {
        pTerminateKDMAPIStream();
        g_kdmapi_active = false;
    }
    if (g_kdmapi_dll) {
        FreeLibrary(g_kdmapi_dll);
        g_kdmapi_dll = NULL;
    }
    if (g_hMidiOut) {
        midiOutClose(g_hMidiOut);
        g_hMidiOut = NULL;
    }
}

void audio_engine_apply_backend(const SkyFxConfig *cfg) {
    close_backends();
    g_event_cursor = 0;

    if (cfg->audio_backend == AUDIO_KDMAPI_XSYNTH) {
        const char *candidates[] = { "OmniMIDI.dll", "xsynth.dll", "KDMAPI.dll" };
        for (int i = 0; i < 3; i++) {
            g_kdmapi_dll = LoadLibraryA(candidates[i]);
            if (g_kdmapi_dll) break;
        }
        if (g_kdmapi_dll) {
            pInitializeKDMAPIStream = (PFN_InitializeKDMAPIStream)(void *)GetProcAddress(g_kdmapi_dll, "InitializeKDMAPIStream");
            pTerminateKDMAPIStream  = (PFN_TerminateKDMAPIStream)(void *)GetProcAddress(g_kdmapi_dll, "TerminateKDMAPIStream");
            pResetKDMAPIStream      = (PFN_ResetKDMAPIStream)(void *)GetProcAddress(g_kdmapi_dll, "ResetKDMAPIStream");
            pSendDirectData         = (PFN_SendDirectData)(void *)GetProcAddress(g_kdmapi_dll, "SendDirectData");
            if (pInitializeKDMAPIStream && pInitializeKDMAPIStream()) {
                g_kdmapi_active = true;
                return;
            }
        }
        if (midiOutOpen(&g_hMidiOut, (UINT)cfg->winmm_port_index, 0, 0, CALLBACK_NULL) == MMSYSERR_NOERROR) {
            return;
        }
        midiOutOpen(&g_hMidiOut, MIDI_MAPPER, 0, 0, CALLBACK_NULL);
        return;
    }

    if (cfg->audio_backend == AUDIO_WINMM) {
        UINT dev_id = (UINT)cfg->winmm_port_index;
        midiOutOpen(&g_hMidiOut, dev_id, 0, 0, CALLBACK_NULL);
    }
}

void audio_engine_init(SkyFxConfig *cfg) {
    audio_engine_apply_backend(cfg);
}

static inline void dispatch_short_msg(uint8_t status, uint8_t d1, uint8_t d2) {
    DWORD packed = (DWORD)status | ((DWORD)d1 << 8) | ((DWORD)d2 << 16);
    if (g_kdmapi_active && pSendDirectData) {
        pSendDirectData(packed);
    } else if (g_hMidiOut) {
        midiOutShortMsg(g_hMidiOut, packed);
    }
}

void audio_engine_all_notes_off(void) {
    if (g_kdmapi_active && pResetKDMAPIStream) {
        pResetKDMAPIStream();
    }
    if (g_hMidiOut) {
        for (uint8_t ch = 0; ch < 16; ch++) {
            midiOutShortMsg(g_hMidiOut, (DWORD)(0xB0 | ch) | (123UL << 8));
        }
    }
    if (g_mci_opened) {
        mciSendStringA("pause skyfx_pre", NULL, 0, NULL);
    }
}

static void start_mci_at_sec(float time_sec) {
    if (!g_prerender_ready) {
        FILE *probe = fopen(g_prerender_file, "rb");
        if (probe) {
            fclose(probe);
            g_prerender_ready = true;
        } else {
            return;
        }
    }
    if (!g_mci_opened) {
        char cmd[768];
        snprintf(cmd, sizeof(cmd), "open \"%s\" type waveaudio alias skyfx_pre", g_prerender_file);
        if (mciSendStringA(cmd, NULL, 0, NULL) != 0) return;
        mciSendStringA("set skyfx_pre time format milliseconds", NULL, 0, NULL);
        g_mci_opened = true;
    }
    DWORD ms = (DWORD)(time_sec * 1000.0f);
    char play_cmd[128];
    snprintf(play_cmd, sizeof(play_cmd), "play skyfx_pre from %lu", (unsigned long)ms);
    mciSendStringA(play_cmd, NULL, 0, NULL);
}

void audio_engine_seek(const MidiSong *song, float time_sec, bool is_playing, const SkyFxConfig *cfg) {
    audio_engine_all_notes_off();
    if (!song || !song->events) return;

    uint32_t l = 0, r = song->event_count;
    while (l < r) {
        uint32_t mid = l + (r - l) / 2;
        if (song->events[mid].time_sec < time_sec) l = mid + 1;
        else r = mid;
    }
    g_event_cursor = l;

    if (cfg->audio_backend == AUDIO_HYBRID_PRERENDER && is_playing) {
        start_mci_at_sec(time_sec);
    }
}

void audio_engine_update(const MidiSong *song, float current_time, bool is_playing, const SkyFxConfig *cfg) {
    if (!is_playing || !song || !song->events) return;
    if (cfg->audio_backend == AUDIO_HYBRID_PRERENDER) return;

    while (g_event_cursor < song->event_count) {
        const RawMidiEvent *ev = &song->events[g_event_cursor];
        if (ev->time_sec > current_time) break;
        dispatch_short_msg(ev->status, ev->data1, ev->data2);
        g_event_cursor++;
    }
}

static void write_wav_header(FILE *f, uint32_t sample_rate, uint32_t data_bytes) {
    uint32_t byte_rate = sample_rate * 4;
    uint32_t riff_size = 36 + data_bytes;
    uint16_t pcm = 1, channels = 2, block_align = 4, bits = 16;
    fwrite("RIFF", 1, 4, f);
    fwrite(&riff_size, 4, 1, f);
    fwrite("WAVEfmt ", 1, 8, f);
    uint32_t fmt_size = 16;
    fwrite(&fmt_size, 4, 1, f);
    fwrite(&pcm, 2, 1, f);
    fwrite(&channels, 2, 1, f);
    fwrite(&sample_rate, 4, 1, f);
    fwrite(&byte_rate, 4, 1, f);
    fwrite(&block_align, 2, 1, f);
    fwrite(&bits, 2, 1, f);
    fwrite("data", 1, 4, f);
    fwrite(&data_bytes, 4, 1, f);
}

// Helper: search for Keppy's MIDI Converter executable in common folders
static bool find_keppy_midi_converter(char *out_exe, size_t max_len) {
    const char *paths[] = {
        "KeppyMIDIConverter.exe",
        "Keppy's MIDI Converter.exe",
        "KMC.exe",
        "C:\\Program Files\\Keppy's MIDI Converter\\KeppyMIDIConverter.exe",
        "C:\\Program Files (x86)\\Keppy's MIDI Converter\\KeppyMIDIConverter.exe",
        "C:\\Program Files\\KeppySoftware\\Keppy's MIDI Converter\\KeppyMIDIConverter.exe",
        "C:\\Program Files (x86)\\KeppySoftware\\Keppy's MIDI Converter\\KeppyMIDIConverter.exe"
    };
    for (int i = 0; i < 7; i++) {
        FILE *f = fopen(paths[i], "rb");
        if (f) {
            fclose(f);
            strncpy(out_exe, paths[i], max_len - 1);
            out_exe[max_len - 1] = '\0';
            return true;
        }
    }
    return false;
}

// Helper: locate BASS / BASSMIDI DLLs either in current folder or inside Keppy's MIDI Converter folder
static HMODULE load_kmc_or_local_dll(const char *dll_name) {
    HMODULE h = LoadLibraryA(dll_name);
    if (h) return h;

    char full_path[512];
    const char *dirs[] = {
        "C:\\Program Files\\Keppy's MIDI Converter",
        "C:\\Program Files (x86)\\Keppy's MIDI Converter",
        "C:\\Program Files\\KeppySoftware\\Keppy's MIDI Converter",
        "C:\\Program Files (x86)\\KeppySoftware\\Keppy's MIDI Converter"
    };
    for (int i = 0; i < 4; i++) {
        snprintf(full_path, sizeof(full_path), "%s\\%s", dirs[i], dll_name);
        h = LoadLibraryA(full_path);
        if (h) return h;
    }
    return NULL;
}

// Built-in C Turbo Synth fallback when neither KMC nor BASSMIDI DLLs are found
static bool builtin_turbo_prerender_wav(const MidiSong *song, const char *out_wav_path) {
    const uint32_t sr = 44100;
    float dur = (song && song->duration_sec > 0.1f) ? song->duration_sec : 2.0f;
    uint32_t total_frames = (uint32_t)(dur * (float)sr);
    if (total_frames == 0) total_frames = sr;

    float *mix = (float *)calloc((size_t)total_frames * 2, sizeof(float));
    if (!mix) return false;

    if (song) {
        for (int k = 0; k < 128; k++) {
            uint32_t count = song->lane_counts[k];
            const MidiNote *lane = song->lanes[k];
            if (!lane || count == 0) continue;

            float freq = 440.0f * powf(2.0f, ((float)k - 69.0f) / 12.0f);
            float omega = 6.2831853f * freq / (float)sr;
            float pan = (float)k / 127.0f;
            float gain_l = (1.0f - pan * 0.45f) * 0.055f;
            float gain_r = (0.55f + pan * 0.45f) * 0.055f;

            uint32_t last_sample_rendered = 0;
            for (uint32_t i = 0; i < count; i++) {
                uint32_t s_start = (uint32_t)(lane[i].start_sec * (float)sr);
                if (s_start < last_sample_rendered && (last_sample_rendered - s_start) > 120) {
                    continue;
                }
                uint32_t s_end = (uint32_t)((lane[i].end_sec + 0.14f) * (float)sr);
                if (s_start >= total_frames) continue;
                if (s_end > total_frames) s_end = total_frames;
                if (s_end - s_start > sr * 2) s_end = s_start + sr * 2;

                float vel = (float)lane[i].velocity / 127.0f;
                uint32_t len = s_end - s_start;
                for (uint32_t t = 0; t < len; t++) {
                    float attack = (t < 88) ? ((float)t / 88.0f) : 1.0f;
                    float env = attack * expf(-(float)t / (0.24f * (float)sr)) * vel;
                    float ph = omega * (float)t;
                    float wave = (sinf(ph) + 0.35f * sinf(ph * 2.0f) + 0.12f * sinf(ph * 3.0f)) * env;

                    size_t idx = (size_t)(s_start + t) * 2;
                    mix[idx]     += wave * gain_l;
                    mix[idx + 1] += wave * gain_r;
                }
                last_sample_rendered = s_start + 88;
            }
        }
    }

    FILE *f = fopen(out_wav_path, "wb");
    if (!f) {
        free(mix);
        return false;
    }

    uint32_t data_bytes = total_frames * 4;
    write_wav_header(f, sr, data_bytes);

    int16_t *pcm = (int16_t *)malloc(65536 * sizeof(int16_t));
    size_t total_samples = (size_t)total_frames * 2;
    size_t pos = 0;
    while (pos < total_samples) {
        size_t chunk = total_samples - pos;
        if (chunk > 65536) chunk = 65536;
        for (size_t j = 0; j < chunk; j++) {
            float s = tanhf(mix[pos + j]);
            pcm[j] = (int16_t)(s * 32000.0f);
        }
        fwrite(pcm, sizeof(int16_t), chunk, f);
        pos += chunk;
    }

    free(pcm);
    free(mix);
    fclose(f);
    return true;
}

bool audio_engine_run_hybrid_prerender(const MidiSong *song, const SkyFxConfig *cfg, const char *out_wav_path) {
    if (!song || !cfg) return false;

    mci_close_prerender();
    g_prerender_ready = false;
    strncpy(g_prerender_file, out_wav_path, sizeof(g_prerender_file) - 1);
    g_prerender_file[sizeof(g_prerender_file) - 1] = '\0';

    bool rendered = false;

    if (cfg->midi_path[0] != '\0') {
        // 1. Direct BASS + BASSMIDI engine (the exact high-speed engine behind Keppy's MIDI Converter, auto-located in KMC folder or local folder)
        HMODULE bass = load_kmc_or_local_dll("bass.dll");
        HMODULE bassmidi = load_kmc_or_local_dll("bassmidi.dll");

        if (bass && bassmidi) {
            PFN_BASS_Init pBASS_Init = (PFN_BASS_Init)(void *)GetProcAddress(bass, "BASS_Init");
            PFN_BASS_Free pBASS_Free = (PFN_BASS_Free)(void *)GetProcAddress(bass, "BASS_Free");
            PFN_BASS_MIDI_StreamCreateFile pCreate = (PFN_BASS_MIDI_StreamCreateFile)(void *)GetProcAddress(bassmidi, "BASS_MIDI_StreamCreateFile");
            PFN_BASS_MIDI_FontInit pFontInit = (PFN_BASS_MIDI_FontInit)(void *)GetProcAddress(bassmidi, "BASS_MIDI_FontInit");
            PFN_BASS_MIDI_StreamSetFonts pSetFonts = (PFN_BASS_MIDI_StreamSetFonts)(void *)GetProcAddress(bassmidi, "BASS_MIDI_StreamSetFonts");
            PFN_BASS_MIDI_FontFree pFontFree = (PFN_BASS_MIDI_FontFree)(void *)GetProcAddress(bassmidi, "BASS_MIDI_FontFree");
            PFN_BASS_ChannelGetData pGetData = (PFN_BASS_ChannelGetData)(void *)GetProcAddress(bass, "BASS_ChannelGetData");
            PFN_BASS_StreamFree pStreamFree = (PFN_BASS_StreamFree)(void *)GetProcAddress(bass, "BASS_StreamFree");

            if (pBASS_Init && pCreate && pGetData) {
                pBASS_Init(0, 44100, 0, NULL, NULL);
                // BASS_STREAM_DECODE (0x200000) | BASS_MIDI_DECAYEND (0x1000) | BASS_MIDI_NOFX (0x8000 for max Black MIDI speed)
                DWORD stream = pCreate(FALSE, cfg->midi_path, 0, 0, 0x200000 | 0x1000, 44100);
                if (stream) {
                    DWORD sf_handle = 0;
                    if (cfg->sf2_path[0] != '\0' && pFontInit && pSetFonts) {
                        sf_handle = pFontInit(cfg->sf2_path, 0);
                        if (sf_handle) {
                            BASS_MIDI_FONT fnt = { sf_handle, -1, 0 };
                            pSetFonts(stream, &fnt, 1);
                        }
                    }

                    FILE *f = fopen(out_wav_path, "wb");
                    if (f) {
                        write_wav_header(f, 44100, 0);
                        uint8_t chunk[65536];
                        uint32_t total_bytes = 0;
                        while (true) {
                            DWORD got = pGetData(stream, chunk, sizeof(chunk));
                            if (got == (DWORD)-1 || got == 0) break;
                            fwrite(chunk, 1, got, f);
                            total_bytes += got;
                        }
                        fseek(f, 0, SEEK_SET);
                        write_wav_header(f, 44100, total_bytes);
                        fclose(f);
                        rendered = (total_bytes > 0);
                    }
                    if (sf_handle && pFontFree) pFontFree(sf_handle);
                    if (pStreamFree) pStreamFree(stream);
                }
                if (pBASS_Free) pBASS_Free();
            }
        }
        if (bassmidi) FreeLibrary(bassmidi);
        if (bass) FreeLibrary(bass);

        // 2. If KeppyMIDIConverter.exe is installed, launch it with the loaded MIDI so user can render via KMC GUI/VSTs
        if (!rendered) {
            char kmc_exe[512];
            if (find_keppy_midi_converter(kmc_exe, sizeof(kmc_exe))) {
                char cmd[1024];
                snprintf(cmd, sizeof(cmd), "start \"\" \"%s\" \"%s\"", kmc_exe, cfg->midi_path);
                system(cmd);
            }
        }
    }

    // 3. Built-in C Turbo Synth fallback so Sky FX never fails Pre-Render
    if (!rendered) {
        rendered = builtin_turbo_prerender_wav(song, out_wav_path);
    }

    g_prerender_ready = rendered;
    return rendered;
}

void audio_engine_shutdown(void) {
    close_backends();
}
