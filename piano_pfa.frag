#version 330 core

in vec2 v_uv;
in vec2 v_size;
in vec4 v_color;

uniform uint u_flags; // bit 3: sine_bar, bit 4: piano_shadows
uniform float u_time;
uniform float u_note_density;
uniform int u_pass_mode; // 0 = white key, 1 = black key, 2 = pastel blue bar / sine wave

out vec4 FragColor;

void main() {
    bool shadows_on = (u_flags & 16u) != 0u;

    if (u_pass_mode == 2) {
        // Pastel blue bar (#89CFF0) or low-height sine wave
        vec3 pastel_blue = vec3(0.537, 0.812, 0.941);

        if ((u_flags & 8u) != 0u) {
            // Low-height sine wave reacting to note density
            float amp = clamp(0.14 + u_note_density * 0.32, 0.14, 0.44);
            float wave_y = 0.5 + sin(v_uv.x * 58.0 + u_time * 14.0) * amp;
            float dist = abs(v_uv.y - wave_y);
            float alpha = smoothstep(0.20, 0.02, dist);
            if (alpha <= 0.01) discard;
            FragColor = vec4(pastel_blue * 1.15, alpha);
            return;
        }

        // Piano From Above style bar with top highlight and bottom drop shadow onto keys
        float bar_grad = mix(0.75, 1.12, v_uv.y);
        vec3 col = pastel_blue * bar_grad;
        if (shadows_on && v_uv.y < 0.25) {
            col *= mix(0.55, 1.0, v_uv.y / 0.25);
        }
        FragColor = vec4(col, 1.0);
        return;
    }

    vec4 col = v_color;

    if (u_pass_mode == 0) {
        // White key with Piano From Above top bar cast shadow and side key-gap shadow
        float side_dist = min(v_uv.x, 1.0 - v_uv.x) * v_size.x;
        float side_shadow = smoothstep(0.0, 2.0, side_dist);
        col.rgb *= mix(0.65, 1.0, side_shadow);

        if (shadows_on) {
            // Cast shadow from the pastel-blue bar at the top of the piano (v_uv.y near 1.0)
            float top_shadow = smoothstep(1.0, 0.82, v_uv.y);
            col.rgb *= mix(0.52, 1.0, top_shadow);
            // Subtle bottom bevel
            float bot_bevel = smoothstep(0.0, 0.06, v_uv.y);
            col.rgb *= mix(0.80, 1.0, bot_bevel);
        }
    } else if (u_pass_mode == 1) {
        // Black key with Piano From Above 3D bevel & cast shadow
        float border_x = min(v_uv.x, 1.0 - v_uv.x) * v_size.x;
        float border_y = min(v_uv.y, 1.0 - v_uv.y) * v_size.y;
        float bevel = smoothstep(0.0, 2.5, min(border_x, border_y));
        col.rgb = mix(col.rgb * 0.45, col.rgb * 1.35 + vec3(0.06), bevel);

        if (shadows_on) {
            float top_shadow = smoothstep(1.0, 0.86, v_uv.y);
            col.rgb *= mix(0.60, 1.0, top_shadow);
        }
    }

    FragColor = col;
}
