#version 330 core

in vec2 v_uv;
in vec2 v_size;
in vec4 v_color;

uniform float u_time;
uniform uint u_flags;

out vec4 FragColor;

// Procedural hash for GPU sparkle texture inside each EmbersX particle
float hash21(vec2 p) {
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}

void main() {
    vec2 centered = (v_uv - 0.5) * 2.0;
    float dist = length(centered);
    if (dist > 1.0) discard;

    // Hot white core + soft radial glow falloff like lyricwulf/EmbersX
    float glow = exp(-dist * dist * 3.8);
    float core = smoothstep(0.45, 0.0, dist);
    float twinkle = 0.8 + 0.2 * sin(u_time * 22.0 + hash21(v_size) * 6.2831);

    vec3 rgb = mix(v_color.rgb * 1.6, vec3(1.0, 0.98, 0.95), core * 0.85) * twinkle;
    float alpha = glow * v_color.a;

    if (alpha < 0.01) discard;
    FragColor = vec4(rgb, alpha);
}
