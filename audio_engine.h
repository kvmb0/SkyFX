#ifndef AUDIO_ENGINE_H
#define AUDIO_ENGINE_H

#include "skyfx.h"
#include <windows.h>

#ifdef __cplusplus
extern "C" {
#endif

#define MAX_WINMM_PORTS 32

typedef struct {
    char port_names[MAX_WINMM_PORTS][128];
    int port_count;
} WinMmPortList;

void audio_engine_init(SkyFxConfig *cfg);
void audio_engine_scan_winmm(WinMmPortList *list);
void audio_engine_apply_backend(const SkyFxConfig *cfg);
void audio_engine_seek(const MidiSong *song, float time_sec, bool is_playing, const SkyFxConfig *cfg);
void audio_engine_update(const MidiSong *song, float current_time, bool is_playing, const SkyFxConfig *cfg);
void audio_engine_all_notes_off(void);
bool audio_engine_run_hybrid_prerender(const MidiSong *song, const SkyFxConfig *cfg, const char *out_wav);
void audio_engine_shutdown(void);

#ifdef __cplusplus
}
#endif

#endif // AUDIO_ENGINE_H
