#include "skyfx.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    uint64_t tick;
    uint8_t status;
    uint8_t data1;
    uint8_t data2;
    uint8_t is_tempo;
    uint32_t tempo_us;
} TempEvent;

static uint32_t read_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static uint16_t read_be16(const uint8_t *p) {
    return ((uint16_t)p[0] << 8) | (uint16_t)p[1];
}

static uint32_t read_vlq(const uint8_t *buf, size_t len, size_t *pos) {
    uint32_t val = 0;
    while (*pos < len) {
        uint8_t b = buf[(*pos)++];
        val = (val << 7) | (b & 0x7F);
        if ((b & 0x80) == 0) break;
    }
    return val;
}

static int cmp_temp_event(const void *a, const void *b) {
    const TempEvent *ea = (const TempEvent *)a;
    const TempEvent *eb = (const TempEvent *)b;
    if (ea->tick < eb->tick) return -1;
    if (ea->tick > eb->tick) return 1;
    if (ea->is_tempo != eb->is_tempo) return eb->is_tempo - ea->is_tempo;
    return 0;
}

static int cmp_midi_note(const void *a, const void *b) {
    const MidiNote *na = (const MidiNote *)a;
    const MidiNote *nb = (const MidiNote *)b;
    if (na->start_sec < nb->start_sec) return -1;
    if (na->start_sec > nb->start_sec) return 1;
    return 0;
}

static void push_note_to_lane(MidiSong *song, MidiNote note) {
    uint8_t k = note.key & 0x7F;
    if (song->lane_counts[k] >= song->lane_caps[k]) {
        uint32_t new_cap = song->lane_caps[k] == 0 ? 1024 : song->lane_caps[k] * 2;
        MidiNote *new_ptr = (MidiNote *)realloc(song->lanes[k], new_cap * sizeof(MidiNote));
        if (!new_ptr) return;
        song->lanes[k] = new_ptr;
        song->lane_caps[k] = new_cap;
    }
    song->lanes[k][song->lane_counts[k]++] = note;
    song->total_notes++;
}

void skyfx_config_default(SkyFxConfig *cfg) {
    memset(cfg, 0, sizeof(SkyFxConfig));
    cfg->audio_backend = AUDIO_KDMAPI_XSYNTH;
    cfg->winmm_port_index = 0;
    cfg->render_backend = RENDER_OPENGL;
    cfg->note_speed = 650.0f;
    cfg->min_note_pixel_height = 1.0f;
    cfg->max_instances_per_frame = 250000;

    cfg->embers_x_mode = false;
    cfg->mode_3d = false;
    cfg->pfa_classic = false;
    cfg->glow_neon = true;
    cfg->particles = true;
    cfg->rounded_notes = true;
    cfg->piano_shadows = true;
    cfg->bar_style = BAR_PASTEL_BLUE;

    cfg->export_width = 1280;
    cfg->export_height = 720;
    cfg->export_fps = 60;
    strcpy(cfg->export_path, "sky_fx_output.mp4");
}

uint32_t skyfx_config_shader_flags(const SkyFxConfig *cfg) {
    uint32_t flags = 0;
    if (cfg->glow_neon && !cfg->pfa_classic) flags |= 1u;
    if (cfg->rounded_notes && !cfg->pfa_classic) flags |= 2u;
    if (cfg->embers_x_mode) flags |= 4u;
    if (cfg->bar_style == BAR_SINE_WAVE) flags |= 8u;
    if (cfg->piano_shadows) flags |= 16u;
    if (cfg->mode_3d) flags |= 32u;
    return flags;
}

void midi_song_free(MidiSong *song) {
    for (int i = 0; i < 128; i++) {
        free(song->lanes[i]);
        song->lanes[i] = NULL;
        song->lane_counts[i] = 0;
        song->lane_caps[i] = 0;
    }
    free(song->events);
    song->events = NULL;
    song->event_count = 0;
    song->total_notes = 0;
    song->duration_sec = 0.0f;
}

bool midi_song_load(MidiSong *song, const char *filepath) {
    midi_song_free(song);

    FILE *f = fopen(filepath, "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    long fsize = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (fsize < 14) {
        fclose(f);
        return false;
    }

    uint8_t *buf = (uint8_t *)malloc((size_t)fsize);
    if (!buf) {
        fclose(f);
        return false;
    }
    if (fread(buf, 1, (size_t)fsize, f) != (size_t)fsize) {
        free(buf);
        fclose(f);
        return false;
    }
    fclose(f);

    if (memcmp(buf, "MThd", 4) != 0) {
        free(buf);
        return false;
    }

    uint32_t hdr_len = read_be32(buf + 4);
    uint16_t num_tracks = read_be16(buf + 10);
    uint16_t division = read_be16(buf + 12);
    double tpq = (division & 0x8000) ? 480.0 : (double)division;

    size_t temp_cap = 65536;
    size_t temp_count = 0;
    TempEvent *temp = (TempEvent *)malloc(temp_cap * sizeof(TempEvent));

    size_t pos = 8 + hdr_len;
    for (uint16_t t = 0; t < num_tracks && pos + 8 <= (size_t)fsize; t++) {
        if (memcmp(buf + pos, "MTrk", 4) != 0) break;
        uint32_t trk_len = read_be32(buf + pos + 4);
        pos += 8;
        size_t trk_end = pos + trk_len;
        if (trk_end > (size_t)fsize) trk_end = (size_t)fsize;

        uint64_t abs_tick = 0;
        uint8_t running_status = 0;

        while (pos < trk_end) {
            uint32_t delta = read_vlq(buf, trk_end, &pos);
            abs_tick += delta;
            if (pos >= trk_end) break;

            uint8_t status = buf[pos];
            if (status & 0x80) {
                pos++;
                if (status < 0xF0) running_status = status;
            } else {
                status = running_status;
            }

            if (status == 0xFF) {
                if (pos >= trk_end) break;
                uint8_t meta_type = buf[pos++];
                uint32_t meta_len = read_vlq(buf, trk_end, &pos);
                if (meta_type == 0x51 && meta_len == 3 && pos + 3 <= trk_end) {
                    uint32_t us = ((uint32_t)buf[pos] << 16) | ((uint32_t)buf[pos + 1] << 8) | (uint32_t)buf[pos + 2];
                    if (temp_count >= temp_cap) {
                        temp_cap *= 2;
                        temp = (TempEvent *)realloc(temp, temp_cap * sizeof(TempEvent));
                    }
                    temp[temp_count++] = (TempEvent){ abs_tick, 0, 0, 0, 1, us };
                }
                pos += meta_len;
            } else if (status == 0xF0 || status == 0xF7) {
                uint32_t syx_len = read_vlq(buf, trk_end, &pos);
                pos += syx_len;
            } else {
                uint8_t cmd = status & 0xF0;
                uint8_t d1 = (pos < trk_end) ? buf[pos++] : 0;
                uint8_t d2 = 0;
                if (cmd != 0xC0 && cmd != 0xD0) {
                    d2 = (pos < trk_end) ? buf[pos++] : 0;
                }
                if (temp_count >= temp_cap) {
                    temp_cap *= 2;
                    temp = (TempEvent *)realloc(temp, temp_cap * sizeof(TempEvent));
                }
                temp[temp_count++] = (TempEvent){ abs_tick, status, d1, d2, 0, 0 };
            }
        }
        pos = trk_end;
    }

    free(buf);
    qsort(temp, temp_count, sizeof(TempEvent), cmp_temp_event);

    song->events = (RawMidiEvent *)malloc(temp_count * sizeof(RawMidiEvent));
    song->event_count = 0;

    float active_start[16][128];
    uint8_t active_vel[16][128];
    for (int c = 0; c < 16; c++) {
        for (int k = 0; k < 128; k++) {
            active_start[c][k] = -1.0f;
            active_vel[c][k] = 0;
        }
    }

    uint64_t last_tempo_tick = 0;
    double last_tempo_sec = 0.0;
    double us_per_qn = 500000.0;
    float max_sec = 1.0f;

    for (size_t i = 0; i < temp_count; i++) {
        TempEvent *ev = &temp[i];
        double now_sec = last_tempo_sec + ((double)(ev->tick - last_tempo_tick) / tpq) * (us_per_qn / 1000000.0);

        if (ev->is_tempo) {
            last_tempo_sec = now_sec;
            last_tempo_tick = ev->tick;
            us_per_qn = (double)ev->tempo_us;
            continue;
        }

        float t_sec = (float)now_sec;
        if (t_sec > max_sec) max_sec = t_sec;

        song->events[song->event_count++] = (RawMidiEvent){ t_sec, ev->status, ev->data1, ev->data2, 0 };

        uint8_t cmd = ev->status & 0xF0;
        uint8_t ch = ev->status & 0x0F;
        uint8_t key = ev->data1 & 0x7F;

        if (cmd == 0x90 && ev->data2 > 0) {
            if (active_start[ch][key] >= 0.0f) {
                float end_t = t_sec > active_start[ch][key] + 0.005f ? t_sec : active_start[ch][key] + 0.005f;
                push_note_to_lane(song, (MidiNote){ active_start[ch][key], end_t, key, ch, active_vel[ch][key], 0 });
            }
            active_start[ch][key] = t_sec;
            active_vel[ch][key] = ev->data2;
        } else if (cmd == 0x80 || (cmd == 0x90 && ev->data2 == 0)) {
            if (active_start[ch][key] >= 0.0f) {
                float end_t = t_sec > active_start[ch][key] + 0.005f ? t_sec : active_start[ch][key] + 0.005f;
                push_note_to_lane(song, (MidiNote){ active_start[ch][key], end_t, key, ch, active_vel[ch][key], 0 });
                active_start[ch][key] = -1.0f;
            }
        }
    }

    free(temp);

    for (int k = 0; k < 128; k++) {
        if (song->lane_counts[k] > 1) {
            qsort(song->lanes[k], song->lane_counts[k], sizeof(MidiNote), cmp_midi_note);
        }
    }

    song->duration_sec = max_sec + 2.0f;
    return true;
}
