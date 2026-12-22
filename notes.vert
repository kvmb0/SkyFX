#version 330 core

layout(location = 0) in vec2 a_quad;
layout(location = 1) in vec4 a_rect;  // x, y, w, h
layout(location = 2) in vec4 a_color; // r, g, b, a

uniform mat4 u_view_proj;
uniform uint u_flags;
uniform float u_screen_h;

out vec2 v_uv;
out vec2 v_size;
out vec4 v_color;
out float v_depth_fade;

void main() {
    vec2 pos = a_rect.xy + a_quad * a_rect.zw;
    v_depth_fade = 1.0;

    // 3D perspective tilt (bit 5)
    if ((u_flags & 32u) != 0u) {
        float norm_y = clamp(pos.y / max(u_screen_h, 1.0), 0.0, 1.0);
        float perspective_scale = mix(1.0, 0.72, norm_y);
        float center_x = 0.5;
        // Convert through NDC-aware horizontal squeeze
        vec4 clip = u_view_proj * vec4(pos, 0.0, 1.0);
        clip.x *= perspective_scale;
        clip.y = mix(clip.y, clip.y * 0.85 + 0.15, norm_y);
        gl_Position = clip;
        v_depth_fade = mix(1.0, 0.65, norm_y);
    } else {
        gl_Position = u_view_proj * vec4(pos, 0.0, 1.0);
    }

    v_uv = a_quad;
    v_size = a_rect.zw;
    v_color = a_color;
}
