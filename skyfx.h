#ifndef SKYFX_H
#define SKYFX_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    AUDIO_KDMAPI_XSYNTH = 0,
    AUDIO_WINMM = 1,
    AUDIO_HYBRID_PRERENDER = 2
} AudioBackend;

typedef enum {
    RENDER_OPENGL = 0,
    RENDER_DIRECTX = 1,
    RENDER_CPU = 2,
    RENDER_PHYSX = 3
} RenderBackend;

typedef enum {
    BAR_PASTEL_BLUE = 0,
    BAR_SINE_WAVE = 1
} BarStyle;

typedef struct {
    float start_sec;
    float end_sec;
    uint8_t key;
    uint8_t channel;
    uint8_t velocity;
    uint8_t _pad;
} MidiNote;

typedef struct {
    float time_sec;
    uint8_t status;
    uint8_t data1;
    uint8_t data2;
    uint8_t _pad;
} RawMidiEvent;

typedef struct {
    float x;
    float y;
    float w;
    float h;
    float r;
    float g;
    float b;
    float a;
} NoteInstance;

typedef struct {
    // Audio settings
    AudioBackend audio_backend;
    int winmm_port_index;
    char sf2_path[512];
    char midi_path[512];

    // Render settings
    RenderBackend render_backend;
    float note_speed;
    float min_note_pixel_height;
    int max_instances_per_frame;

    // Sky FX & EmbersX toggles
    bool embers_x_mode;
    bool mode_3d;
    bool pfa_classic;
    bool glow_neon;
    bool particles;
    bool rounded_notes;
    bool piano_shadows;
    BarStyle bar_style;

    // Video export
    int export_width;
    int export_height;
    int export_fps;
    char export_path[512];
} SkyFxConfig;

typedef struct {
    MidiNote *lanes[128];
    uint32_t lane_counts[128];
    uint32_t lane_caps[128];

    RawMidiEvent *events;
    uint32_t event_count;
    uint32_t total_notes;
    float duration_sec;
} MidiSong;

void skyfx_config_default(SkyFxConfig *cfg);
uint32_t skyfx_config_shader_flags(const SkyFxConfig *cfg);

bool midi_song_load(MidiSong *song, const char *filepath);
void midi_song_free(MidiSong *song);

#ifdef __cplusplus
}
#endif

#endif // SKYFX_H
