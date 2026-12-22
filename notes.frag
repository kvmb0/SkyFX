#version 330 core

in vec2 v_uv;
in vec2 v_size;
in vec4 v_color;
in float v_depth_fade;

uniform uint u_flags; // 1: glow, 2: rounded, 4: embers_x, 8: sine_bar, 16: shadows
uniform float u_time;

out vec4 FragColor;

void main() {
    vec4 col = v_color;
    vec2 half_size = v_size * 0.5;
    vec2 p = (v_uv - 0.5) * v_size;

    // Rounded Notes SDF (bit 1)
    if ((u_flags & 2u) != 0u) {
        float radius = min(4.0, min(half_size.x, half_size.y));
        vec2 q = abs(p) - half_size + radius;
        float dist = length(max(q, vec2(0.0))) + min(max(q.x, q.y), 0.0) - radius;
        if (dist > 0.0) discard;
        // Soft anti-aliased edge
        col.a *= smoothstep(0.5, -0.5, dist);
    }

    // Piano From Above style shading & subtle 3D bevel shadow on notes
    float edge_dist = min(half_size.x - abs(p.x), half_size.y - abs(p.y));
    float bevel = smoothstep(0.0, 2.5, edge_dist);
    col.rgb *= mix(0.68, 1.08, bevel);

    // Glow / Neon Mode + EmbersX bright core (bits 0 and 2)
    if ((u_flags & 1u) != 0u || (u_flags & 4u) != 0u) {
        float core = smoothstep(0.0, 4.0, edge_dist);
        float pulse = 0.92 + 0.08 * sin(u_time * 8.0 + v_uv.y * 6.0);
        col.rgb = mix(col.rgb * 1.45 * pulse, vec3(1.0, 1.0, 1.0), core * 0.62);
    }

    col.rgb *= v_depth_fade;
    FragColor = col;
}
