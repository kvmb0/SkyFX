#include "renderer_ui.h"
#include <gl/GL.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef char GLchar;
typedef ptrdiff_t GLsizeiptr;
typedef ptrdiff_t GLintptr;

#define GL_ARRAY_BUFFER 0x8892
#define GL_DYNAMIC_DRAW 0x88E8
#define GL_STATIC_DRAW 0x88E4
#define GL_FRAGMENT_SHADER 0x8B30
#define GL_VERTEX_SHADER 0x8B31

typedef void (APIENTRY *PFNGLGENBUFFERSPROC)(GLsizei n, GLuint *buffers);
typedef void (APIENTRY *PFNGLBINDBUFFERPROC)(GLenum target, GLuint buffer);
typedef void (APIENTRY *PFNGLBUFFERDATAPROC)(GLenum target, GLsizeiptr size, const void *data, GLenum usage);
typedef void (APIENTRY *PFNGLBUFFERSUBDATAPROC)(GLenum target, GLintptr offset, GLsizeiptr size, const void *data);
typedef void (APIENTRY *PFNGLGENVERTEXARRAYSPROC)(GLsizei n, GLuint *arrays);
typedef void (APIENTRY *PFNGLBINDVERTEXARRAYPROC)(GLuint array);
typedef void (APIENTRY *PFNGLENABLEVERTEXATTRIBARRAYPROC)(GLuint index);
typedef void (APIENTRY *PFNGLVERTEXATTRIBPOINTERPROC)(GLuint index, GLint size, GLenum type, GLboolean normalized, GLsizei stride, const void *pointer);
typedef void (APIENTRY *PFNGLVERTEXATTRIBDIVISORPROC)(GLuint index, GLuint divisor);
typedef void (APIENTRY *PFNGLDRAWARRAYSINSTANCEDPROC)(GLenum mode, GLint first, GLsizei count, GLsizei instancecount);
typedef GLuint (APIENTRY *PFNGLCREATESHADERPROC)(GLenum type);
typedef void (APIENTRY *PFNGLSHADERSOURCEPROC)(GLuint shader, GLsizei count, const GLchar *const *string, const GLint *length);
typedef void (APIENTRY *PFNGLCOMPILESHADERPROC)(GLuint shader);
typedef GLuint (APIENTRY *PFNGLCREATEPROGRAMPROC)(void);
typedef void (APIENTRY *PFNGLATTACHSHADERPROC)(GLuint program, GLuint shader);
typedef void (APIENTRY *PFNGLLINKPROGRAMPROC)(GLuint program);
typedef void (APIENTRY *PFNGLUSEPROGRAMPROC)(GLuint program);
typedef GLint (APIENTRY *PFNGLGETUNIFORMLOCATIONPROC)(GLuint program, const GLchar *name);
typedef void (APIENTRY *PFNGLUNIFORMMATRIX4FVPROC)(GLint location, GLsizei count, GLboolean transpose, const GLfloat *value);
typedef void (APIENTRY *PFNGLUNIFORM1UIPROC)(GLint location, GLuint v0);
typedef void (APIENTRY *PFNGLUNIFORM1FPROC)(GLint location, GLfloat v0);
typedef void (APIENTRY *PFNGLUNIFORM1IPROC)(GLint location, GLint v0);

static PFNGLGENBUFFERSPROC glGenBuffers;
static PFNGLBINDBUFFERPROC glBindBuffer;
static PFNGLBUFFERDATAPROC glBufferData;
static PFNGLBUFFERSUBDATAPROC glBufferSubData;
static PFNGLGENVERTEXARRAYSPROC glGenVertexArrays;
static PFNGLBINDVERTEXARRAYPROC glBindVertexArray;
static PFNGLENABLEVERTEXATTRIBARRAYPROC glEnableVertexAttribArray;
static PFNGLVERTEXATTRIBPOINTERPROC glVertexAttribPointer;
static PFNGLVERTEXATTRIBDIVISORPROC glVertexAttribDivisor;
static PFNGLDRAWARRAYSINSTANCEDPROC glDrawArraysInstanced;
static PFNGLCREATESHADERPROC glCreateShader;
static PFNGLSHADERSOURCEPROC glShaderSource;
static PFNGLCOMPILESHADERPROC glCompileShader;
static PFNGLCREATEPROGRAMPROC glCreateProgram;
static PFNGLATTACHSHADERPROC glAttachShader;
static PFNGLLINKPROGRAMPROC glLinkProgram;
static PFNGLUSEPROGRAMPROC glUseProgram;
static PFNGLGETUNIFORMLOCATIONPROC glGetUniformLocation;
static PFNGLUNIFORMMATRIX4FVPROC glUniformMatrix4fv;
static PFNGLUNIFORM1UIPROC glUniform1ui;
static PFNGLUNIFORM1FPROC glUniform1f;
static PFNGLUNIFORM1IPROC glUniform1i;

typedef struct {
    float x, y, vx, vy, life, max_life, size;
    float r, g, b;
} ShaderParticle;

#define MAX_SHADER_PARTICLES 12288

static GLuint g_vao = 0, g_quad_vbo = 0, g_inst_vbo = 0;
static GLuint g_prog_notes = 0, g_prog_piano = 0, g_prog_particles = 0;
static NoteInstance *g_batch_buf = NULL;
static int g_batch_cap = 0;
static ShaderParticle g_particles[MAX_SHADER_PARTICLES];
static int g_particle_count = 0;
static float g_key_press_anim[128] = {0};

static const float CHANNEL_COLORS[16][3] = {
    {0.25f, 0.65f, 1.00f}, {1.00f, 0.35f, 0.45f}, {0.30f, 0.90f, 0.50f}, {1.00f, 0.80f, 0.25f},
    {0.75f, 0.40f, 1.00f}, {0.25f, 0.90f, 0.90f}, {1.00f, 0.55f, 0.20f}, {0.95f, 0.45f, 0.80f},
    {0.45f, 0.75f, 1.00f}, {0.60f, 0.95f, 0.35f}, {1.00f, 0.45f, 0.60f}, {0.40f, 0.50f, 1.00f},
    {0.95f, 0.70f, 0.40f}, {0.35f, 0.85f, 0.70f}, {0.85f, 0.50f, 0.95f}, {0.80f, 0.85f, 0.95f}
};

// Embedded fallback shaders so visualizer always works even if .frag/.vert files are missing
static const char *EMBEDDED_VS =
"#version 330 core\n"
"layout(location = 0) in vec2 a_quad;\n"
"layout(location = 1) in vec4 a_rect;\n"
"layout(location = 2) in vec4 a_color;\n"
"uniform mat4 u_view_proj;\n"
"uniform uint u_flags;\n"
"uniform float u_screen_h;\n"
"out vec2 v_uv; out vec2 v_size; out vec4 v_color; out float v_depth;\n"
"void main() {\n"
"    vec2 pos = a_rect.xy + a_quad * a_rect.zw;\n"
"    v_depth = 1.0;\n"
"    vec4 clip = u_view_proj * vec4(pos, 0.0, 1.0);\n"
"    if ((u_flags & 32u) != 0u) {\n"
"        float ny = clamp(pos.y / max(u_screen_h, 1.0), 0.0, 1.0);\n"
"        clip.x *= mix(1.0, 0.72, ny);\n"
"        clip.y = mix(clip.y, clip.y * 0.84 + 0.16, ny);\n"
"        v_depth = mix(1.0, 0.65, ny);\n"
"    }\n"
"    gl_Position = clip;\n"
"    v_uv = a_quad; v_size = a_rect.zw; v_color = a_color;\n"
"}\n";

static const char *EMBEDDED_NOTES_FS =
"#version 330 core\n"
"in vec2 v_uv; in vec2 v_size; in vec4 v_color; in float v_depth;\n"
"uniform uint u_flags; uniform float u_time;\n"
"out vec4 FragColor;\n"
"void main() {\n"
"    vec4 col = v_color;\n"
"    vec2 hs = v_size * 0.5;\n"
"    vec2 p = (v_uv - 0.5) * v_size;\n"
"    if ((u_flags & 2u) != 0u) {\n"
"        float r = min(4.0, min(hs.x, hs.y));\n"
"        vec2 q = abs(p) - hs + r;\n"
"        float d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;\n"
"        if (d > 0.0) discard;\n"
"    }\n"
"    float ed = min(hs.x - abs(p.x), hs.y - abs(p.y));\n"
"    col.rgb *= mix(0.68, 1.08, smoothstep(0.0, 2.5, ed));\n"
"    if ((u_flags & 1u) != 0u || (u_flags & 4u) != 0u) {\n"
"        float core = smoothstep(0.0, 4.0, ed);\n"
"        col.rgb = mix(col.rgb * 1.45, vec3(1.0), core * 0.62);\n"
"    }\n"
"    col.rgb *= v_depth;\n"
"    FragColor = col;\n"
"}\n";

static const char *EMBEDDED_PIANO_FS =
"#version 330 core\n"
"in vec2 v_uv; in vec2 v_size; in vec4 v_color;\n"
"uniform uint u_flags; uniform float u_time; uniform float u_note_density; uniform int u_pass_mode;\n"
"out vec4 FragColor;\n"
"void main() {\n"
"    bool sh = (u_flags & 16u) != 0u;\n"
"    if (u_pass_mode == 2) {\n"
"        vec3 pb = vec3(0.537, 0.812, 0.941);\n"
"        if ((u_flags & 8u) != 0u) {\n"
"            float amp = clamp(0.14 + u_note_density * 0.32, 0.14, 0.44);\n"
"            float wy = 0.5 + sin(v_uv.x * 58.0 + u_time * 14.0) * amp;\n"
"            float a = smoothstep(0.20, 0.02, abs(v_uv.y - wy));\n"
"            if (a <= 0.01) discard;\n"
"            FragColor = vec4(pb * 1.15, a); return;\n"
"        }\n"
"        vec3 col = pb * mix(0.75, 1.12, v_uv.y);\n"
"        if (sh && v_uv.y < 0.25) col *= mix(0.55, 1.0, v_uv.y / 0.25);\n"
"        FragColor = vec4(col, 1.0); return;\n"
"    }\n"
"    vec4 col = v_color;\n"
"    if (u_pass_mode == 0) {\n"
"        float sd = min(v_uv.x, 1.0 - v_uv.x) * v_size.x;\n"
"        col.rgb *= mix(0.65, 1.0, smoothstep(0.0, 2.0, sd));\n"
"        if (sh) {\n"
"            col.rgb *= mix(0.52, 1.0, smoothstep(1.0, 0.82, v_uv.y));\n"
"            col.rgb *= mix(0.80, 1.0, smoothstep(0.0, 0.06, v_uv.y));\n"
"        }\n"
"    } else {\n"
"        float bx = min(v_uv.x, 1.0 - v_uv.x) * v_size.x;\n"
"        float by = min(v_uv.y, 1.0 - v_uv.y) * v_size.y;\n"
"        col.rgb = mix(col.rgb * 0.45, col.rgb * 1.35 + vec3(0.06), smoothstep(0.0, 2.5, min(bx, by)));\n"
"        if (sh) col.rgb *= mix(0.60, 1.0, smoothstep(1.0, 0.86, v_uv.y));\n"
"    }\n"
"    FragColor = col;\n"
"}\n";

static const char *EMBEDDED_PARTICLES_FS =
"#version 330 core\n"
"in vec2 v_uv; in vec2 v_size; in vec4 v_color;\n"
"uniform float u_time;\n"
"out vec4 FragColor;\n"
"void main() {\n"
"    float d = length((v_uv - 0.5) * 2.0);\n"
"    if (d > 1.0) discard;\n"
"    float glow = exp(-d * d * 3.8);\n"
"    float core = smoothstep(0.45, 0.0, d);\n"
"    vec3 rgb = mix(v_color.rgb * 1.6, vec3(1.0, 0.98, 0.95), core * 0.85);\n"
"    FragColor = vec4(rgb, glow * v_color.a);\n"
"}\n";

static char *read_text_file(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *buf = (char *)malloc((size_t)sz + 1);
    if (!buf) { fclose(f); return NULL; }
    size_t read_bytes = fread(buf, 1, (size_t)sz, f);
    buf[read_bytes] = '\0';
    fclose(f);
    return buf;
}

static GLuint build_shader_program_with_fallback(const char *vs_path, const char *fs_path, const char *fb_vs, const char *fb_fs) {
    char *vs_disk = read_text_file(vs_path);
    char *fs_disk = read_text_file(fs_path);
    const char *vptr = vs_disk ? vs_disk : fb_vs;
    const char *fptr = fs_disk ? fs_disk : fb_fs;

    GLuint vs = glCreateShader(GL_VERTEX_SHADER);
    glShaderSource(vs, 1, &vptr, NULL);
    glCompileShader(vs);

    GLuint fs = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(fs, 1, &fptr, NULL);
    glCompileShader(fs);

    GLuint prog = glCreateProgram();
    glAttachShader(prog, vs);
    glAttachShader(prog, fs);
    glLinkProgram(prog);

    free(vs_disk);
    free(fs_disk);
    return prog;
}

#define LOAD_GL(type, name) name = (type)(void *)wglGetProcAddress(#name)

bool renderer_gl_init(HWND hwnd, int max_instances) {
    (void)hwnd;
    LOAD_GL(PFNGLGENBUFFERSPROC, glGenBuffers);
    LOAD_GL(PFNGLBINDBUFFERPROC, glBindBuffer);
    LOAD_GL(PFNGLBUFFERDATAPROC, glBufferData);
    LOAD_GL(PFNGLBUFFERSUBDATAPROC, glBufferSubData);
    LOAD_GL(PFNGLGENVERTEXARRAYSPROC, glGenVertexArrays);
    LOAD_GL(PFNGLBINDVERTEXARRAYPROC, glBindVertexArray);
    LOAD_GL(PFNGLENABLEVERTEXATTRIBARRAYPROC, glEnableVertexAttribArray);
    LOAD_GL(PFNGLVERTEXATTRIBPOINTERPROC, glVertexAttribPointer);
    LOAD_GL(PFNGLVERTEXATTRIBDIVISORPROC, glVertexAttribDivisor);
    LOAD_GL(PFNGLDRAWARRAYSINSTANCEDPROC, glDrawArraysInstanced);
    LOAD_GL(PFNGLCREATESHADERPROC, glCreateShader);
    LOAD_GL(PFNGLSHADERSOURCEPROC, glShaderSource);
    LOAD_GL(PFNGLCOMPILESHADERPROC, glCompileShader);
    LOAD_GL(PFNGLCREATEPROGRAMPROC, glCreateProgram);
    LOAD_GL(PFNGLATTACHSHADERPROC, glAttachShader);
    LOAD_GL(PFNGLLINKPROGRAMPROC, glLinkProgram);
    LOAD_GL(PFNGLUSEPROGRAMPROC, glUseProgram);
    LOAD_GL(PFNGLGETUNIFORMLOCATIONPROC, glGetUniformLocation);
    LOAD_GL(PFNGLUNIFORMMATRIX4FVPROC, glUniformMatrix4fv);
    LOAD_GL(PFNGLUNIFORM1UIPROC, glUniform1ui);
    LOAD_GL(PFNGLUNIFORM1FPROC, glUniform1f);
    LOAD_GL(PFNGLUNIFORM1IPROC, glUniform1i);

    if (!glGenVertexArrays || !glDrawArraysInstanced) return false;

    g_prog_notes = build_shader_program_with_fallback("notes.vert", "notes.frag", EMBEDDED_VS, EMBEDDED_NOTES_FS);
    g_prog_piano = build_shader_program_with_fallback("notes.vert", "piano_pfa.frag", EMBEDDED_VS, EMBEDDED_PIANO_FS);
    g_prog_particles = build_shader_program_with_fallback("notes.vert", "embers_particles.frag", EMBEDDED_VS, EMBEDDED_PARTICLES_FS);

    g_batch_cap = max_instances;
    g_batch_buf = (NoteInstance *)malloc((size_t)g_batch_cap * sizeof(NoteInstance));

    float quad[12] = {
        0.0f, 0.0f,  1.0f, 0.0f,  1.0f, 1.0f,
        0.0f, 0.0f,  1.0f, 1.0f,  0.0f, 1.0f
    };

    glGenVertexArrays(1, &g_vao);
    glBindVertexArray(g_vao);

    glGenBuffers(1, &g_quad_vbo);
    glBindBuffer(GL_ARRAY_BUFFER, g_quad_vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), (void *)0);

    glGenBuffers(1, &g_inst_vbo);
    glBindBuffer(GL_ARRAY_BUFFER, g_inst_vbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(g_batch_cap * sizeof(NoteInstance)), NULL, GL_DYNAMIC_DRAW);

    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(NoteInstance), (void *)0);
    glVertexAttribDivisor(1, 1);

    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(NoteInstance), (void *)(4 * sizeof(float)));
    glVertexAttribDivisor(2, 1);

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    return true;
}

static void make_ortho_matrix(float *m, float l, float r, float b, float t) {
    memset(m, 0, 16 * sizeof(float));
    m[0] = 2.0f / (r - l);
    m[5] = 2.0f / (t - b);
    m[10] = -1.0f;
    m[12] = -(r + l) / (r - l);
    m[13] = -(t + b) / (t - b);
    m[15] = 1.0f;
}

static void draw_instanced_batch(GLuint prog, const NoteInstance *items, int count, const float *ortho, uint32_t flags, float time_sec, float screen_h, float density, int pass_mode) {
    if (count <= 0 || !prog) return;
    glUseProgram(prog);
    glUniformMatrix4fv(glGetUniformLocation(prog, "u_view_proj"), 1, GL_FALSE, ortho);
    glUniform1ui(glGetUniformLocation(prog, "u_flags"), flags);
    glUniform1f(glGetUniformLocation(prog, "u_time"), time_sec);
    glUniform1f(glGetUniformLocation(prog, "u_screen_h"), screen_h);
    glUniform1f(glGetUniformLocation(prog, "u_note_density"), density);
    glUniform1i(glGetUniformLocation(prog, "u_pass_mode"), pass_mode);

    glBindVertexArray(g_vao);
    glBindBuffer(GL_ARRAY_BUFFER, g_inst_vbo);
    glBufferSubData(GL_ARRAY_BUFFER, 0, (GLsizeiptr)(count * sizeof(NoteInstance)), items);
    glDrawArraysInstanced(GL_TRIANGLES, 0, 6, count);
}

void renderer_gl_render_frame(
    int width,
    int height,
    const MidiSong *song,
    float current_time,
    float dt,
    const SkyFxConfig *cfg,
    int *out_visible_notes
) {
    float w = (float)(width > 1 ? width : 1);
    float h = (float)(height > 1 ? height : 1);
    glViewport(0, 0, width, height);

    if (cfg->embers_x_mode) glClearColor(0.012f, 0.016f, 0.032f, 1.0f);
    else glClearColor(0.045f, 0.05f, 0.068f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    float ortho[16];
    make_ortho_matrix(ortho, 0.0f, w, 0.0f, h);
    uint32_t flags = skyfx_config_shader_flags(cfg);

    float piano_h = h * 0.145f;
    if (piano_h < 75.0f) piano_h = 75.0f;
    if (piano_h > 145.0f) piano_h = 145.0f;
    float bar_h = (cfg->bar_style == BAR_SINE_WAVE) ? 20.0f : 9.0f;
    float playfield_y = piano_h + bar_h;
    float visible_window = (h - playfield_y) / (cfg->note_speed > 10.0f ? cfg->note_speed : 10.0f);

    float white_w = w / 75.0f;
    float black_w = white_w * 0.62f;
    float key_x[128], key_w[128];
    bool is_black[128];
    float w_idx = 0.0f;

    for (int k = 0; k < 128; k++) {
        int m = k % 12;
        bool blk = (m == 1 || m == 3 || m == 6 || m == 8 || m == 10);
        is_black[k] = blk;
        if (!blk) {
            key_x[k] = w_idx * white_w;
            key_w[k] = white_w;
            w_idx += 1.0f;
        } else {
            key_x[k] = w_idx * white_w - black_w * 0.5f;
            key_w[k] = black_w;
        }
    }

    int batch_count = 0;
    int active_hits = 0;
    bool active_keys[128] = {false};
    float active_col[128][3];

    // Subtle vertical octave guide lines in background
    for (int oct = 0; oct <= 10; oct++) {
        int k = oct * 12;
        if (k < 128 && batch_count < g_batch_cap) {
            NoteInstance *line = &g_batch_buf[batch_count++];
            line->x = key_x[k];
            line->y = playfield_y;
            line->w = 1.0f;
            line->h = h - playfield_y;
            line->r = 0.16f; line->g = 0.20f; line->b = 0.28f; line->a = 0.25f;
        }
    }

    for (int k = 0; k < 128; k++) {
        uint32_t count = song->lane_counts[k];
        if (count == 0) continue;
        const MidiNote *lane = song->lanes[k];

        uint32_t l = 0, r = count;
        while (l < r) {
            uint32_t mid = l + (r - l) / 2;
            if (lane[mid].end_sec < current_time) l = mid + 1;
            else r = mid;
        }

        float last_top = -100.0f;
        for (uint32_t i = l; i < count; i++) {
            const MidiNote *n = &lane[i];
            if (n->start_sec > current_time + visible_window) break;
            if (batch_count >= cfg->max_instances_per_frame || batch_count >= g_batch_cap) break;

            float cr = CHANNEL_COLORS[n->channel & 15][0];
            float cg = CHANNEL_COLORS[n->channel & 15][1];
            float cb = CHANNEL_COLORS[n->channel & 15][2];
            if (cfg->embers_x_mode) {
                cr = 0.30f; cg = 0.80f; cb = 1.0f;
            }

            if (n->start_sec <= current_time && n->end_sec >= current_time) {
                active_keys[k] = true;
                active_col[k][0] = cr;
                active_col[k][1] = cg;
                active_col[k][2] = cb;
                active_hits++;

                if ((cfg->particles || cfg->embers_x_mode) && g_particle_count < MAX_SHADER_PARTICLES) {
                    float rnd = sinf((float)(k * 97) + current_time * 37.0f + (float)i);
                    ShaderParticle *p = &g_particles[g_particle_count++];
                    p->x = key_x[k] + key_w[k] * 0.5f;
                    p->y = playfield_y + 2.0f;
                    p->vx = rnd * 110.0f;
                    p->vy = 75.0f + fabsf(rnd) * 195.0f;
                    p->life = 0.50f;
                    p->max_life = 0.50f;
                    p->size = 7.5f;
                    p->r = cr; p->g = cg; p->b = cb;
                }
            }

            float y0 = playfield_y + ((n->start_sec > current_time ? n->start_sec - current_time : 0.0f)) * cfg->note_speed;
            float y1 = playfield_y + (n->end_sec - current_time) * cfg->note_speed;
            float nh = y1 - y0;
            if (nh < cfg->min_note_pixel_height) nh = cfg->min_note_pixel_height;

            if (cfg->render_backend != RENDER_CPU && y0 < last_top && nh <= 2.0f && batch_count > 0) {
                NoteInstance *prev = &g_batch_buf[batch_count - 1];
                float new_top = (prev->y + prev->h > y0 + nh) ? (prev->y + prev->h) : (y0 + nh);
                prev->h = new_top - prev->y;
                last_top = new_top;
                continue;
            }

            NoteInstance *inst = &g_batch_buf[batch_count++];
            inst->x = key_x[k] + 0.5f;
            inst->y = y0;
            inst->w = (key_w[k] - 1.0f > 1.0f) ? (key_w[k] - 1.0f) : 1.0f;
            inst->h = nh;
            inst->r = cr; inst->g = cg; inst->b = cb; inst->a = 1.0f;
            last_top = y0 + nh;
        }
    }

    if (out_visible_notes) *out_visible_notes = batch_count;
    float density = (float)active_hits / 40.0f;
    if (density > 1.0f) density = 1.0f;

    draw_instanced_batch(g_prog_notes, g_batch_buf, batch_count, ortho, flags, current_time, h, density, 0);

    // EmbersX / PhysX Shader Particles
    if (g_particle_count > 0) {
        int p_inst_count = 0;
        float grav = (cfg->render_backend == RENDER_PHYSX) ? -360.0f : -95.0f;
        int write_idx = 0;
        for (int i = 0; i < g_particle_count; i++) {
            ShaderParticle p = g_particles[i];
            p.life -= dt;
            p.vy += grav * dt;
            p.x += p.vx * dt;
            p.y += p.vy * dt;
            if (p.life > 0.0f) {
                g_particles[write_idx++] = p;
                if (p_inst_count < g_batch_cap) {
                    NoteInstance *inst = &g_batch_buf[p_inst_count++];
                    inst->x = p.x - p.size * 0.5f;
                    inst->y = p.y - p.size * 0.5f;
                    inst->w = p.size;
                    inst->h = p.size;
                    inst->r = p.r; inst->g = p.g; inst->b = p.b;
                    inst->a = p.life / p.max_life;
                }
            }
        }
        g_particle_count = write_idx;
        glBlendFunc(GL_SRC_ALPHA, GL_ONE); // Additive glow for sparks
        draw_instanced_batch(g_prog_particles, g_batch_buf, p_inst_count, ortho, flags, current_time, h, density, 0);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    }

    // Smooth key press depression animation
    for (int k = 0; k < 128; k++) {
        float target = active_keys[k] ? 1.0f : 0.0f;
        g_key_press_anim[k] += (target - g_key_press_anim[k]) * (dt * 28.0f > 1.0f ? 1.0f : dt * 28.0f);
    }

    // White Keys
    int w_count = 0;
    for (int k = 0; k < 128; k++) {
        if (!is_black[k]) {
            NoteInstance *inst = &g_batch_buf[w_count++];
            float press_offset = g_key_press_anim[k] * 4.0f;
            inst->x = key_x[k]; inst->y = -press_offset;
            inst->w = white_w - 0.5f; inst->h = piano_h;
            if (active_keys[k]) {
                inst->r = active_col[k][0]; inst->g = active_col[k][1]; inst->b = active_col[k][2];
            } else {
                inst->r = 0.94f; inst->g = 0.95f; inst->b = 0.97f;
            }
            inst->a = 1.0f;
        }
    }
    draw_instanced_batch(g_prog_piano, g_batch_buf, w_count, ortho, flags, current_time, h, density, 0);

    // Black Keys
    int b_count = 0;
    for (int k = 0; k < 128; k++) {
        if (is_black[k]) {
            NoteInstance *inst = &g_batch_buf[b_count++];
            float press_offset = g_key_press_anim[k] * 3.0f;
            inst->x = key_x[k]; inst->y = piano_h * 0.36f - press_offset;
            inst->w = black_w; inst->h = piano_h * 0.64f;
            if (active_keys[k]) {
                inst->r = active_col[k][0]; inst->g = active_col[k][1]; inst->b = active_col[k][2];
            } else {
                inst->r = 0.11f; inst->g = 0.12f; inst->b = 0.15f;
            }
            inst->a = 1.0f;
        }
    }
    draw_instanced_batch(g_prog_piano, g_batch_buf, b_count, ortho, flags, current_time, h, density, 1);

    // Pastel-Blue Bar / Low-Height Sine Wave
    NoteInstance bar_inst = { 0.0f, piano_h, w, bar_h, 0.537f, 0.812f, 0.941f, 1.0f };
    draw_instanced_batch(g_prog_piano, &bar_inst, 1, ortho, flags, current_time, h, density, 2);
}

void renderer_gl_shutdown(void) {
    free(g_batch_buf);
    g_batch_buf = NULL;
}

bool ffmpeg_export_video(
    HWND hwnd,
    int width,
    int height,
    int fps,
    const MidiSong *song,
    const SkyFxConfig *cfg,
    const char *wav_path,
    const char *out_mp4
) {
    (void)hwnd;
    char cmd[1024];
    snprintf(
        cmd, sizeof(cmd),
        "ffmpeg -y -f rawvideo -pixel_format rgba -video_size %dx%d -framerate %d -i - -i \"%s\" "
        "-c:v libx264 -preset fast -crf 16 -pix_fmt yuv420p -vf vflip -c:a aac -b:a 320k -shortest \"%s\"",
        width, height, fps, wav_path, out_mp4
    );

    FILE *pipe = _popen(cmd, "wb");
    if (!pipe) return false;

    size_t frame_bytes = (size_t)width * (size_t)height * 4;
    uint8_t *pixels = (uint8_t *)malloc(frame_bytes);
    if (!pixels) { _pclose(pipe); return false; }

    int total_frames = (int)ceilf(song->duration_sec * (float)fps);
    float dt = 1.0f / (float)fps;

    for (int f = 0; f < total_frames; f++) {
        float t = (float)f * dt;
        renderer_gl_render_frame(width, height, song, t, dt, cfg, NULL);
        glFinish();
        glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
        fwrite(pixels, 1, frame_bytes, pipe);
    }

    free(pixels);
    _pclose(pipe);
    return true;
}

// =========================================================================
// DARK MODERN STUDIO GUI (Custom Owner-Drawn Win32 Settings & Control Window)
// =========================================================================

enum {
    ID_BTN_OPEN_MIDI = 101,
    ID_BTN_PLAY_PAUSE = 102,
    ID_BTN_STOP = 103,
    ID_BTN_OPEN_SF2 = 104,
    ID_BTN_PRERENDER = 105,
    ID_BTN_EXPORT_MP4 = 106,

    ID_CMB_AUDIO = 201,
    ID_CMB_WINMM = 202,
    ID_CMB_RENDER = 203,
    ID_CMB_BAR = 204,

    ID_CHK_EMBERSX = 301,
    ID_CHK_3D = 302,
    ID_CHK_PFA = 303,
    ID_CHK_GLOW = 304,
    ID_CHK_PARTICLES = 305,
    ID_CHK_ROUNDED = 306,
    ID_CHK_SHADOWS = 307,

    ID_SLD_SPEED = 401
};

static HWND g_settings_hwnd = NULL;
static SkyFxConfig *g_ui_cfg = NULL;
static UiActions *g_ui_actions = NULL;
static HBRUSH g_br_bg = NULL;
static HBRUSH g_br_card = NULL;
static HBRUSH g_br_accent = NULL;

static void draw_styled_button(const DRAWITEMSTRUCT *dis) {
    HDC hdc = dis->hDC;
    RECT rc = dis->rcItem;
    bool pressed = (dis->itemState & ODS_SELECTED) != 0;
    bool is_primary = (dis->CtlID == ID_BTN_PLAY_PAUSE || dis->CtlID == ID_BTN_EXPORT_MP4);

    COLORREF bg = is_primary
        ? (pressed ? RGB(45, 130, 195) : RGB(68, 168, 238))
        : (pressed ? RGB(38, 43, 56) : RGB(48, 54, 70));
    COLORREF border = is_primary ? RGB(137, 207, 240) : RGB(75, 85, 108);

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
    SetTextColor(hdc, is_primary ? RGB(15, 20, 28) : RGB(232, 238, 248));
    DrawTextA(hdc, text, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

static LRESULT CALLBACK SettingsWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_ERASEBKGND: {
            HDC hdc = (HDC)wParam;
            RECT rc;
            GetClientRect(hwnd, &rc);
            FillRect(hdc, &rc, g_br_bg);

            // Card panels for clean visual grouping
            HPEN pen = CreatePen(PS_SOLID, 1, RGB(52, 60, 78));
            SelectObject(hdc, pen);
            SelectObject(hdc, g_br_card);
            RoundRect(hdc, 12, 48, rc.right - 12, 182, 10, 10);   // Audio Card
            RoundRect(hdc, 12, 192, rc.right - 12, 304, 10, 10);  // Render & Speed Card
            RoundRect(hdc, 12, 314, rc.right - 12, 526, 10, 10);  // Shaders & FX Card
            DeleteObject(pen);
            return 1;
        }

        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLORBTN: {
            HDC hdc = (HDC)wParam;
            SetTextColor(hdc, RGB(220, 228, 242));
            SetBkMode(hdc, TRANSPARENT);
            return (LRESULT)g_br_card;
        }

        case WM_DRAWITEM: {
            const DRAWITEMSTRUCT *dis = (const DRAWITEMSTRUCT *)lParam;
            if (dis->CtlType == ODT_BUTTON) {
                draw_styled_button(dis);
                return TRUE;
            }
            break;
        }

        case WM_HSCROLL: {
            if (g_ui_cfg && (HWND)lParam == GetDlgItem(hwnd, ID_SLD_SPEED)) {
                int pos = (int)SendDlgItemMessageA(hwnd, ID_SLD_SPEED, 0x0400 /*TBM_GETPOS*/, 0, 0);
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
                            g_ui_cfg->glow_neon = true;
                            g_ui_cfg->particles = true;
                            g_ui_cfg->rounded_notes = true;
                            g_ui_cfg->pfa_classic = false;
                            SendDlgItemMessageA(hwnd, ID_CHK_GLOW, BM_SETCHECK, BST_CHECKED, 0);
                            SendDlgItemMessageA(hwnd, ID_CHK_PARTICLES, BM_SETCHECK, BST_CHECKED, 0);
                            SendDlgItemMessageA(hwnd, ID_CHK_ROUNDED, BM_SETCHECK, BST_CHECKED, 0);
                            SendDlgItemMessageA(hwnd, ID_CHK_PFA, BM_SETCHECK, BST_UNCHECKED, 0);
                        }
                        break;
                    case ID_CHK_3D:
                        g_ui_cfg->mode_3d = (SendDlgItemMessageA(hwnd, id, BM_GETCHECK, 0, 0) == BST_CHECKED);
                        break;
                    case ID_CHK_PFA:
                        g_ui_cfg->pfa_classic = (SendDlgItemMessageA(hwnd, id, BM_GETCHECK, 0, 0) == BST_CHECKED);
                        break;
                    case ID_CHK_GLOW:
                        g_ui_cfg->glow_neon = (SendDlgItemMessageA(hwnd, id, BM_GETCHECK, 0, 0) == BST_CHECKED);
                        break;
                    case ID_CHK_PARTICLES:
                        g_ui_cfg->particles = (SendDlgItemMessageA(hwnd, id, BM_GETCHECK, 0, 0) == BST_CHECKED);
                        break;
                    case ID_CHK_ROUNDED:
                        g_ui_cfg->rounded_notes = (SendDlgItemMessageA(hwnd, id, BM_GETCHECK, 0, 0) == BST_CHECKED);
                        break;
                    case ID_CHK_SHADOWS:
                        g_ui_cfg->piano_shadows = (SendDlgItemMessageA(hwnd, id, BM_GETCHECK, 0, 0) == BST_CHECKED);
                        break;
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

void settings_window_create(
    HINSTANCE hInstance,
    HWND parent_hwnd,
    SkyFxConfig *cfg,
    const WinMmPortList *ports,
    UiActions *actions
) {
    g_ui_cfg = cfg;
    g_ui_actions = actions;

    g_br_bg = CreateSolidBrush(RGB(20, 23, 31));
    g_br_card = CreateSolidBrush(RGB(30, 35, 46));
    g_br_accent = CreateSolidBrush(RGB(137, 207, 240));

    WNDCLASSA wc = {0};
    wc.lpfnWndProc = SettingsWndProc;
    wc.hInstance = hInstance;
    wc.hbrBackground = g_br_bg;
    wc.lpszClassName = "SkyFxDarkStudioWnd";
    RegisterClassA(&wc);

    g_settings_hwnd = CreateWindowExA(
        WS_EX_TOOLWINDOW,
        "SkyFxDarkStudioWnd",
        "Sky FX Studio — Audio, Shaders & FX",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
        40, 40, 430, 620,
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

    // Top Transport Bar
    MAKE_CTRL("BUTTON", "Open MIDI...", BS_OWNERDRAW, 12, 10, 125, 30, ID_BTN_OPEN_MIDI);
    MAKE_CTRL("BUTTON", "Play / Pause", BS_OWNERDRAW, 145, 10, 145, 30, ID_BTN_PLAY_PAUSE);
    MAKE_CTRL("BUTTON", "Stop", BS_OWNERDRAW, 298, 10, 104, 30, ID_BTN_STOP);

    // Card 1: Audio Engine
    MAKE_CTRL("STATIC", "AUDIO ENGINE", 0, 24, 54, 200, 18, 0);
    MAKE_CTRL("STATIC", "Backend:", 0, 24, 78, 110, 20, 0);
    MAKE_CTRL("COMBOBOX", "", CBS_DROPDOWNLIST, 140, 75, 250, 120, ID_CMB_AUDIO);
    SendDlgItemMessageA(g_settings_hwnd, ID_CMB_AUDIO, CB_ADDSTRING, 0, (LPARAM)"KDMAPI (XSynth / OmniMIDI)");
    SendDlgItemMessageA(g_settings_hwnd, ID_CMB_AUDIO, CB_ADDSTRING, 0, (LPARAM)"WinMM (GS Wavetable / OmniMIDI)");
    SendDlgItemMessageA(g_settings_hwnd, ID_CMB_AUDIO, CB_ADDSTRING, 0, (LPARAM)"Pre-Render (BASSMIDI + XSynth)");
    SendDlgItemMessageA(g_settings_hwnd, ID_CMB_AUDIO, CB_SETCURSEL, cfg->audio_backend, 0);

    MAKE_CTRL("STATIC", "WinMM Port:", 0, 24, 110, 110, 20, 0);
    MAKE_CTRL("COMBOBOX", "", CBS_DROPDOWNLIST, 140, 107, 250, 140, ID_CMB_WINMM);
    for (int i = 0; i < ports->port_count; i++) {
        SendDlgItemMessageA(g_settings_hwnd, ID_CMB_WINMM, CB_ADDSTRING, 0, (LPARAM)ports->port_names[i]);
    }
    SendDlgItemMessageA(g_settings_hwnd, ID_CMB_WINMM, CB_SETCURSEL, 0, 0);

    MAKE_CTRL("BUTTON", "Select SF2...", BS_OWNERDRAW, 24, 142, 175, 28, ID_BTN_OPEN_SF2);
    MAKE_CTRL("BUTTON", "Turbo Pre-Render", BS_OWNERDRAW, 210, 142, 180, 28, ID_BTN_PRERENDER);

    // Card 2: Renderer & Speed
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
    MAKE_CTRL("msctls_trackbar32", "", 0x0010 /*TBS_NOTICKS*/, 180, 280, 210, 20, ID_SLD_SPEED);
    SendDlgItemMessageA(g_settings_hwnd, ID_SLD_SPEED, 0x0406 /*TBM_SETRANGE*/, TRUE, MAKELONG(150, 2000));
    SendDlgItemMessageA(g_settings_hwnd, ID_SLD_SPEED, 0x0405 /*TBM_SETPOS*/, TRUE, (LPARAM)cfg->note_speed);

    // Card 3: Sky FX & Shaders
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

    // Bottom Export Button
    MAKE_CTRL("BUTTON", "Render to Video (FFmpeg MP4 + Audio)", BS_OWNERDRAW, 12, 536, 390, 36, ID_BTN_EXPORT_MP4);
    #undef MAKE_CTRL
}

void settings_window_show(bool show) {
    if (g_settings_hwnd) {
        ShowWindow(g_settings_hwnd, show ? SW_SHOW : SW_HIDE);
    }
}
