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

// True 3D perspective highway vertex shader (converges to vanishing point + passes under keyboard)
static const char *EMBEDDED_VS =
"#version 330 core\n"
"layout(location = 0) in vec2 a_quad;\n"
"layout(location = 1) in vec4 a_rect;\n"
"layout(location = 2) in vec4 a_color;\n"
"uniform mat4 u_view_proj;\n"
"uniform uint u_flags;\n"
"uniform float u_screen_h;\n"
"uniform float u_screen_w;\n"
"uniform float u_playfield_y;\n"
"out vec2 v_uv; out vec2 v_size; out vec4 v_color; out float v_depth;\n"
"void main() {\n"
"    vec2 pos = a_rect.xy + a_quad * a_rect.zw;\n"
"    v_depth = 1.0;\n"
"    if ((u_flags & 32u) != 0u) {\n"
"        float half_w = max(u_screen_w * 0.5, 1.0);\n"
"        float nx = (pos.x - half_w) / half_w;\n"
"        float h_span = max(u_screen_h - u_playfield_y, 1.0);\n"
"        float t = (pos.y - u_playfield_y) / h_span;\n"
"        float depth_denom = max(1.0 + t * 5.8, 0.28);\n"
"        float persp = 1.0 / depth_denom;\n"
"        float x_scale = (t >= 0.0) ? (0.93 * persp) : (0.93 + (-t) * 0.35);\n"
"        float proj_x = half_w + nx * half_w * x_scale;\n"
"        float proj_y;\n"
"        if (t >= 0.0) {\n"
"            float horizon_y = u_screen_h * 0.995;\n"
"            float frac = (1.0 - persp) / (1.0 - (1.0 / 6.8));\n"
"            proj_y = u_playfield_y + clamp(frac, 0.0, 1.05) * (horizon_y - u_playfield_y);\n"
"        } else {\n"
"            proj_y = u_playfield_y + t * h_span * 1.15;\n"
"        }\n"
"        gl_Position = u_view_proj * vec4(proj_x, proj_y, 0.0, 1.0);\n"
"        v_depth = clamp(persp * 1.15, 0.35, 1.0);\n"
"    } else {\n"
"        gl_Position = u_view_proj * vec4(pos, 0.0, 1.0);\n"
"    }\n"
"    v_uv = a_quad; v_size = a_rect.zw; v_color = a_color;\n"
"}\n";

static const char *EMBEDDED_NOTES_FS =
"#version 330 core\n"
"in vec2 v_uv; in vec2 v_size; in vec4 v_color; in float v_depth;\n"
"uniform uint u_flags;\n"
"out vec4 FragColor;\n"
"void main() {\n"
"    vec4 col = v_color;\n"
"    vec2 hs = v_size * 0.5;\n"
"    vec2 p = (v_uv - 0.5) * v_size;\n"
"    if ((u_flags & 2u) != 0u && (u_flags & 32u) == 0u) {\n"
"        float r = min(4.0, min(hs.x, hs.y));\n"
"        vec2 q = abs(p) - hs + r;\n"
"        float d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;\n"
"        if (d > 0.0) discard;\n"
"    }\n"
"    float ed = min(hs.x - abs(p.x), hs.y - abs(p.y));\n"
"    col.rgb *= mix(0.72, 1.10, smoothstep(0.0, 2.5, ed));\n"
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
"    } else if (u_pass_mode == 1) {\n"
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
"out vec4 FragColor;\n"
"void main() {\n"
"    float d = length((v_uv - 0.5) * 2.0);\n"
"    if (d > 1.0) discard;\n"
"    float glow = exp(-d * d * 3.8);\n"
"    float core = smoothstep(0.45, 0.0, d);\n"
"    vec3 rgb = mix(v_color.rgb * 1.6, vec3(1.0, 0.98, 0.95), core * 0.85);\n"
"    FragColor = vec4(rgb, glow * v_color.a);\n"
"}\n";

static GLuint build_shader_program(const char *vs_src, const char *fs_src) {
    GLuint vs = glCreateShader(GL_VERTEX_SHADER);
    glShaderSource(vs, 1, &vs_src, NULL);
    glCompileShader(vs);

    GLuint fs = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(fs, 1, &fs_src, NULL);
    glCompileShader(fs);

    GLuint prog = glCreateProgram();
    glAttachShader(prog, vs);
    glAttachShader(prog, fs);
    glLinkProgram(prog);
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

    g_prog_notes = build_shader_program(EMBEDDED_VS, EMBEDDED_NOTES_FS);
    g_prog_piano = build_shader_program(EMBEDDED_VS, EMBEDDED_PIANO_FS);
    g_prog_particles = build_shader_program(EMBEDDED_VS, EMBEDDED_PARTICLES_FS);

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

static void draw_instanced_batch(
    GLuint prog,
    const NoteInstance *items,
    int count,
    const float *ortho,
    uint32_t flags,
    float time_sec,
    float screen_w,
    float screen_h,
    float playfield_y,
    float density,
    int pass_mode
) {
    if (count <= 0 || !prog) return;
    glUseProgram(prog);
    glUniformMatrix4fv(glGetUniformLocation(prog, "u_view_proj"), 1, GL_FALSE, ortho);
    glUniform1ui(glGetUniformLocation(prog, "u_flags"), flags);
    glUniform1f(glGetUniformLocation(prog, "u_time"), time_sec);
    glUniform1f(glGetUniformLocation(prog, "u_screen_w"), screen_w);
    glUniform1f(glGetUniformLocation(prog, "u_screen_h"), screen_h);
    glUniform1f(glGetUniformLocation(prog, "u_playfield_y"), playfield_y);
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
    else if (cfg->mode_3d) glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    else glClearColor(0.045f, 0.05f, 0.068f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    float ortho[16];
    make_ortho_matrix(ortho, 0.0f, w, 0.0f, h);
    uint32_t flags = skyfx_config_shader_flags(cfg);

    float bottom_margin = cfg->mode_3d ? (h * 0.065f) : 0.0f;
    float piano_h = h * 0.145f;
    if (piano_h < 75.0f) piano_h = 75.0f;
    if (piano_h > 145.0f) piano_h = 145.0f;
    float bar_h = (cfg->bar_style == BAR_SINE_WAVE) ? 20.0f : 9.0f;
    float playfield_y = bottom_margin + piano_h + bar_h;
    float top_limit = h - 42.0f;

    float base_window = (top_limit - playfield_y) / (cfg->note_speed > 10.0f ? cfg->note_speed : 10.0f);
    float visible_window = cfg->mode_3d ? (base_window * 4.5f) : base_window;
    float past_tail = cfg->mode_3d ? 0.35f : 0.0f;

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

    if (!cfg->mode_3d) {
        for (int oct = 0; oct <= 10; oct++) {
            int k = oct * 12;
            if (k < 128 && batch_count < g_batch_cap) {
                NoteInstance *line = &g_batch_buf[batch_count++];
                line->x = key_x[k]; line->y = playfield_y;
                line->w = 1.0f; line->h = top_limit - playfield_y;
                line->r = 0.16f; line->g = 0.20f; line->b = 0.28f; line->a = 0.25f;
            }
        }
    }

    for (int k = 0; k < 128; k++) {
        uint32_t count = song->lane_counts[k];
        if (count == 0) continue;
        const MidiNote *lane = song->lanes[k];

        uint32_t l = 0, r = count;
        while (l < r) {
            uint32_t mid = l + (r - l) / 2;
            if (lane[mid].end_sec < current_time - past_tail) l = mid + 1;
            else r = mid;
        }

        float last_top = -1000.0f;
        for (uint32_t i = l; i < count; i++) {
            const MidiNote *n = &lane[i];
            if (n->start_sec > current_time + visible_window) break;
            if (batch_count >= cfg->max_instances_per_frame || batch_count >= g_batch_cap) break;

            float cr = CHANNEL_COLORS[n->channel & 15][0];
            float cg = CHANNEL_COLORS[n->channel & 15][1];
            float cb = CHANNEL_COLORS[n->channel & 15][2];
            if (cfg->embers_x_mode) { cr = 0.30f; cg = 0.80f; cb = 1.0f; }

            if (n->start_sec <= current_time && n->end_sec >= current_time) {
                active_keys[k] = true;
                active_col[k][0] = cr; active_col[k][1] = cg; active_col[k][2] = cb;
                active_hits++;

                if ((cfg->particles || cfg->embers_x_mode) && g_particle_count < MAX_SHADER_PARTICLES) {
                    float rnd = sinf((float)(k * 97) + current_time * 37.0f + (float)i);
                    ShaderParticle *p = &g_particles[g_particle_count++];
                    p->x = key_x[k] + key_w[k] * 0.5f;
                    p->y = playfield_y + 2.0f;
                    p->vx = rnd * 110.0f;
                    p->vy = 75.0f + fabsf(rnd) * 195.0f;
                    p->life = 0.50f; p->max_life = 0.50f; p->size = 7.5f;
                    p->r = cr; p->g = cg; p->b = cb;
                }
            }

            float start_rel = cfg->mode_3d ? (n->start_sec - current_time) : ((n->start_sec > current_time) ? (n->start_sec - current_time) : 0.0f);
            float y0 = playfield_y + start_rel * cfg->note_speed;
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
            inst->x = key_x[k] + 0.5f; inst->y = y0;
            inst->w = (key_w[k] - 1.0f > 1.0f) ? (key_w[k] - 1.0f) : 1.0f; inst->h = nh;
            inst->r = cr; inst->g = cg; inst->b = cb; inst->a = 1.0f;
            last_top = y0 + nh;
        }
    }

    if (out_visible_notes) *out_visible_notes = batch_count;
    float density = (float)active_hits / 40.0f;
    if (density > 1.0f) density = 1.0f;

    // 1. Render 3D/2D falling notes (for 3D highway, draw keyboard first so notes can pass in front/below, or notes first then keyboard)
    draw_instanced_batch(g_prog_notes, g_batch_buf, batch_count, ortho, flags, current_time, w, h, playfield_y, density, 0);

    // 2. Render particles
    if (g_particle_count > 0) {
        int p_inst_count = 0;
        float grav = (cfg->render_backend == RENDER_PHYSX) ? -360.0f : -95.0f;
        int write_idx = 0;
        for (int i = 0; i < g_particle_count; i++) {
            ShaderParticle p = g_particles[i];
            p.life -= dt; p.vy += grav * dt; p.x += p.vx * dt; p.y += p.vy * dt;
            if (p.life > 0.0f) {
                g_particles[write_idx++] = p;
                if (p_inst_count < g_batch_cap) {
                    NoteInstance *inst = &g_batch_buf[p_inst_count++];
                    inst->x = p.x - p.size * 0.5f; inst->y = p.y - p.size * 0.5f;
                    inst->w = p.size; inst->h = p.size;
                    inst->r = p.r; inst->g = p.g; inst->b = p.b;
                    inst->a = p.life / p.max_life;
                }
            }
        }
        g_particle_count = write_idx;
        glBlendFunc(GL_SRC_ALPHA, GL_ONE);
        draw_instanced_batch(g_prog_particles, g_batch_buf, p_inst_count, ortho, flags, current_time, w, h, playfield_y, density, 0);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    }

    // 3. Render Keyboard & Bar
    for (int k = 0; k < 128; k++) {
        float target = active_keys[k] ? 1.0f : 0.0f;
        g_key_press_anim[k] += (target - g_key_press_anim[k]) * (dt * 28.0f > 1.0f ? 1.0f : dt * 28.0f);
    }

    uint32_t piano_flags = flags & ~32u;
    float kb_inset = cfg->mode_3d ? (w * 0.035f) : 0.0f;
    float kb_scale = (w - kb_inset * 2.0f) / w;

    int w_count = 0;
    for (int k = 0; k < 128; k++) {
        if (!is_black[k]) {
            NoteInstance *inst = &g_batch_buf[w_count++];
            inst->x = kb_inset + key_x[k] * kb_scale;
            inst->y = bottom_margin - g_key_press_anim[k] * 4.0f;
            inst->w = (white_w - 0.5f) * kb_scale;
            inst->h = piano_h;
            if (active_keys[k]) { inst->r = active_col[k][0]; inst->g = active_col[k][1]; inst->b = active_col[k][2]; }
            else { inst->r = 0.94f; inst->g = 0.95f; inst->b = 0.97f; }
            inst->a = 1.0f;
        }
    }
    draw_instanced_batch(g_prog_piano, g_batch_buf, w_count, ortho, piano_flags, current_time, w, h, playfield_y, density, 0);

    int b_count = 0;
    for (int k = 0; k < 128; k++) {
        if (is_black[k]) {
            NoteInstance *inst = &g_batch_buf[b_count++];
            inst->x = kb_inset + key_x[k] * kb_scale;
            inst->y = bottom_margin + piano_h * 0.36f - g_key_press_anim[k] * 3.0f;
            inst->w = black_w * kb_scale;
            inst->h = piano_h * 0.64f;
            if (active_keys[k]) { inst->r = active_col[k][0]; inst->g = active_col[k][1]; inst->b = active_col[k][2]; }
            else { inst->r = 0.11f; inst->g = 0.12f; inst->b = 0.15f; }
            inst->a = 1.0f;
        }
    }
    draw_instanced_batch(g_prog_piano, g_batch_buf, b_count, ortho, piano_flags, current_time, w, h, playfield_y, density, 1);

    NoteInstance bar_inst = { kb_inset, bottom_margin + piano_h, w - kb_inset * 2.0f, bar_h, 0.537f, 0.812f, 0.941f, 1.0f };
    draw_instanced_batch(g_prog_piano, &bar_inst, 1, ortho, piano_flags, current_time, w, h, playfield_y, density, 2);
}

void renderer_gl_shutdown(void) {
    free(g_batch_buf);
    g_batch_buf = NULL;
}

bool ffmpeg_export_video(HWND hwnd, int width, int height, int fps, const MidiSong *song, const SkyFxConfig *cfg, const char *wav_path, const char *out_mp4) {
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
