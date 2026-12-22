window.SKYFX_SHADERS = {
  NOTE_VS: `#version 300 es
layout(location = 0) in vec2 a_quad;
layout(location = 1) in vec4 a_rect;
layout(location = 2) in vec4 a_color;
uniform vec2 u_res;
uniform int u_is_3d;
uniform float u_piano_top;
out vec2 v_uv;
out vec2 v_size;
out vec4 v_color;
out float v_depth;
void main() {
  vec2 pos = a_rect.xy + a_quad * a_rect.zw;
  v_uv = a_quad;
  v_size = a_rect.zw;
  v_color = a_color;
  v_depth = 1.0;
  if (u_is_3d == 1) {
    float rel_y = (pos.y - u_piano_top) / max(1.0, (u_res.y - u_piano_top));
    float t = clamp(rel_y, -0.25, 1.5);
    float persp = 1.0 / (1.0 + max(t, -0.18) * 4.6);
    float cx = u_res.x * 0.5;
    pos.x = cx + (pos.x - cx) * persp;
    float screen_y = u_piano_top + (u_res.y - u_piano_top) * (1.0 - persp);
    pos.y = (t < 0.0) ? (u_piano_top + t * (u_res.y - u_piano_top) * 0.65) : screen_y;
    v_depth = persp;
  }
  vec2 ndc = (pos / u_res) * 2.0 - 1.0;
  gl_Position = vec4(ndc, 0.0, 1.0);
}`,

  NOTE_FS: `#version 300 es
precision highp float;
in vec2 v_uv;
in vec2 v_size;
in vec4 v_color;
in float v_depth;
uniform int u_flags;
out vec4 fragColor;
void main() {
  vec4 col = v_color;
  vec2 p = (v_uv - 0.5) * v_size;
  vec2 hs = v_size * 0.5;
  if ((u_flags & 2) != 0 && (u_flags & 8) == 0) {
    float r = min(4.0, min(hs.x, hs.y));
    vec2 q = abs(p) - hs + r;
    float d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
    if (d > 0.0) discard;
  }
  if ((u_flags & 8) != 0) {
    float bx = smoothstep(0.0, 1.8, hs.x - abs(p.x));
    float by = smoothstep(0.0, 1.8, hs.y - abs(p.y));
    col.rgb *= mix(0.55, 1.15, bx * by);
  } else if ((u_flags & 1) != 0 || (u_flags & 4) != 0) {
    float edge = min(hs.x - abs(p.x), hs.y - abs(p.y));
    float core = smoothstep(0.0, 3.5, edge);
    col.rgb = mix(col.rgb * 1.4, vec3(1.0), core * 0.65);
  }
  col.rgb *= mix(0.45, 1.0, v_depth);
  fragColor = col;
}`,

  PIANO_FS: `#version 300 es
precision highp float;
in vec2 v_uv;
in vec2 v_size;
in vec4 v_color;
in float v_depth;
uniform int u_pass_mode;
uniform int u_bar_sine;
uniform float u_time;
uniform float u_density;
out vec4 fragColor;
void main() {
  vec4 col = v_color;
  vec2 p = (v_uv - 0.5) * v_size;
  vec2 hs = v_size * 0.5;
  if (u_pass_mode == 0) {
    float side = min(v_uv.x, 1.0 - v_uv.x) * v_size.x;
    col.rgb *= mix(0.62, 1.0, smoothstep(0.0, 2.0, side));
    col.rgb *= mix(1.0, 0.58, smoothstep(0.80, 1.0, v_uv.y));
    col.rgb *= mix(0.75, 1.0, smoothstep(0.0, 0.06, v_uv.y));
  } else if (u_pass_mode == 1) {
    float bx = smoothstep(0.0, 2.5, hs.x - abs(p.x));
    float by = smoothstep(0.0, 2.5, hs.y - abs(p.y));
    col.rgb = mix(col.rgb * 0.45, col.rgb * 1.35 + 0.06, bx * by);
  } else if (u_pass_mode == 2) {
    vec3 pastel = vec3(0.537, 0.812, 0.941);
    if (u_bar_sine == 1) {
      float amp = clamp(0.14 + u_density * 0.32, 0.14, 0.44);
      float wy = 0.5 + sin(v_uv.x * 58.0 + u_time * 14.0) * amp;
      float alpha = smoothstep(0.20, 0.02, abs(v_uv.y - wy));
      if (alpha <= 0.01) discard;
      col = vec4(pastel * 1.2, alpha);
    } else {
      float grad = mix(0.75, 1.12, v_uv.y);
      float contact = smoothstep(0.0, 0.25, v_uv.y);
      col = vec4(pastel * grad * mix(0.55, 1.0, contact), 1.0);
    }
  }
  fragColor = col;
}`,

  PARTICLE_FS: `#version 300 es
precision highp float;
in vec2 v_uv;
in vec4 v_color;
out vec4 fragColor;
void main() {
  float d = length(v_uv * 2.0 - 1.0);
  if (d > 1.0) discard;
  float glow = exp(-d * d * 3.8);
  fragColor = vec4(mix(v_color.rgb, vec3(1.0), glow * 0.7) * glow, glow * v_color.a);
}`
};
