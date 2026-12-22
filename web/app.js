const NOTE_VS = `#version 300 es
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
}`;

const NOTE_FS = `#version 300 es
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
}`;

const PIANO_FS = `#version 300 es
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
}`;

const PARTICLE_FS = `#version 300 es
precision highp float;
in vec2 v_uv;
in vec4 v_color;
out vec4 fragColor;
void main() {
  float d = length(v_uv * 2.0 - 1.0);
  if (d > 1.0) discard;
  float glow = exp(-d * d * 3.8);
  fragColor = vec4(mix(v_color.rgb, vec3(1.0), glow * 0.7) * glow, glow * v_color.a);
}`;

function parseMidi(buffer) {
  const view = new DataView(buffer);
  let pos = 0;
  const readStr = (len) => {
    let s = '';
    for (let i = 0; i < len; i++) s += String.fromCharCode(view.getUint8(pos++));
    return s;
  };
  const readVar = () => {
    let val = 0, b;
    do { b = view.getUint8(pos++); val = (val << 7) | (b & 0x7F); } while (b & 0x80);
    return val;
  };
  if (readStr(4) !== 'MThd') throw new Error('Invalid MIDI');
  const hdrLen = view.getUint32(pos); pos += 6;
  const numTracks = view.getUint16(pos); pos += 2;
  const division = view.getUint16(pos); pos += 2 + (hdrLen - 6);
  const rawEvents = [];
  const tempoMap = [{ tick: 0, usPerQn: 500000 }];

  for (let t = 0; t < numTracks; t++) {
    if (pos + 8 > view.byteLength) break;
    const chunkId = readStr(4);
    const chunkLen = view.getUint32(pos); pos += 4;
    const endPos = pos + chunkLen;
    if (chunkId !== 'MTrk') { pos = endPos; continue; }
    let tick = 0, running = 0;
    while (pos < endPos) {
      tick += readVar();
      let status = view.getUint8(pos);
      if (status < 0x80) status = running;
      else { pos++; if (status < 0xF0) running = status; }
      if (status === 0xFF) {
        const meta = view.getUint8(pos++);
        const len = readVar();
        if (meta === 0x51 && len === 3) {
          tempoMap.push({ tick, usPerQn: (view.getUint8(pos) << 16) | (view.getUint8(pos + 1) << 8) | view.getUint8(pos + 2) });
        }
        pos += len;
      } else if (status === 0xF0 || status === 0xF7) {
        pos += readVar();
      } else {
        const cmd = status & 0xF0, ch = status & 0x0F;
        const d1 = view.getUint8(pos++);
        const d2 = (cmd === 0xC0 || cmd === 0xD0) ? 0 : view.getUint8(pos++);
        if (cmd === 0x90 || cmd === 0x80 || cmd === 0xC0) {
          rawEvents.push({ tick, cmd, ch, key: d1, vel: d2 });
        }
      }
    }
    pos = endPos;
  }

  rawEvents.sort((a, b) => a.tick - b.tick);
  tempoMap.sort((a, b) => a.tick - b.tick);

  const notesByKey = Array.from({ length: 128 }, () => []);
  const audioEvents = [];
  const active = Array.from({ length: 16 }, () => new Array(128).fill(null));
  let tIdx = 0, lastTick = 0, lastSec = 0, curUs = 500000, totalNotes = 0, maxSec = 0;

  for (const ev of rawEvents) {
    while (tIdx + 1 < tempoMap.length && tempoMap[tIdx + 1].tick <= ev.tick) {
      const nxt = tempoMap[tIdx + 1];
      lastSec += ((nxt.tick - lastTick) / division) * (curUs / 1e6);
      lastTick = nxt.tick; curUs = nxt.usPerQn; tIdx++;
    }
    const sec = lastSec + ((ev.tick - lastTick) / division) * (curUs / 1e6);
    if (sec > maxSec) maxSec = sec;

    if (ev.cmd === 0xC0) {
      audioEvents.push({ time: sec, type: 'pc', ch: ev.ch, key: ev.key, vel: 0 });
    } else if (ev.cmd === 0x90 && ev.vel > 0) {
      audioEvents.push({ time: sec, type: 'on', ch: ev.ch, key: ev.key, vel: ev.vel });
      if (active[ev.ch][ev.key] !== null) {
        const st = active[ev.ch][ev.key];
        notesByKey[ev.key].push({ start: st, end: Math.max(sec, st + 0.005), ch: ev.ch });
        totalNotes++;
      }
      active[ev.ch][ev.key] = sec;
    } else {
      audioEvents.push({ time: sec, type: 'off', ch: ev.ch, key: ev.key, vel: 0 });
      const st = active[ev.ch][ev.key];
      if (st !== null) {
        notesByKey[ev.key].push({ start: st, end: Math.max(sec, st + 0.005), ch: ev.ch });
        totalNotes++;
        active[ev.ch][ev.key] = null;
      }
    }
  }
  for (let k = 0; k < 128; k++) notesByKey[k].sort((a, b) => a.start - b.start);
  audioEvents.sort((a, b) => a.time - b.time);
  return { notesByKey, audioEvents, totalNotes, duration: maxSec + 2.0 };
}

function generateBlackMidiDemo() {
  const notesByKey = Array.from({ length: 128 }, () => []);
  const audioEvents = [];
  let totalNotes = 0;
  for (let t = 0.5; t < 26.0; t += 0.015) {
    const wave = Math.sin(t * 2.5) * 35 + 64;
    const spread = Math.floor(14 + Math.abs(Math.sin(t * 1.3)) * 28);
    for (let i = -spread; i <= spread; i += 2) {
      const k = Math.max(0, Math.min(127, Math.floor(wave + i)));
      const ch = (k + Math.floor(t * 4)) % 16;
      notesByKey[k].push({ start: t, end: t + 0.04, ch });
      audioEvents.push({ time: t, type: 'on', ch, key: k, vel: 100 });
      audioEvents.push({ time: t + 0.04, type: 'off', ch, key: k, vel: 0 });
      totalNotes++;
    }
  }
  for (let k = 0; k < 128; k++) notesByKey[k].sort((a, b) => a.start - b.start);
  audioEvents.sort((a, b) => a.time - b.time);
  return { notesByKey, audioEvents, totalNotes, duration: 28.0 };
}

// ================= DEDICATED AUDIO SCHEDULER WITH SEEK SUPPORT =================
class WebAudioSynth {
  constructor() {
    this.ctx = null;
    this.midiOut = null;
    this.mode = 'synth';
    this.lastTrigger = new Float32Array(128).fill(-1);
    this.cursor = 0;
    this.activeVoices = new Set();
  }

  init() {
    if (!this.ctx) this.ctx = new (window.AudioContext || window.webkitAudioContext)();
    if (this.ctx.state === 'suspended') this.ctx.resume();
  }

  // Полный сброс состояния при перемотке, паузе или смене трека
  seek(song, timeSec) {
    this.allNotesOff();
    this.lastTrigger.fill(-1); // Сбрасываем ограничитель спама, иначе при перемотке назад ноты молчат!
    if (!song || !song.audioEvents) {
      this.cursor = 0;
      return;
    }
    let lo = 0, hi = song.audioEvents.length;
    while (lo < hi) {
      const mid = (lo + hi) >>> 1;
      if (song.audioEvents[mid].time < timeSec) lo = mid + 1;
      else hi = mid;
    }
    this.cursor = lo;
  }

  allNotesOff() {
    if (this.midiOut) {
      for (let ch = 0; ch < 16; ch++) {
        this.midiOut.send([0xB0 | ch, 123, 0]); // All Notes Off
        this.midiOut.send([0xB0 | ch, 120, 0]); // All Sound Off
      }
    }
    for (const v of this.activeVoices) {
      try {
        v.gain.cancelScheduledValues(0);
        v.gain.setValueAtTime(0.0001, this.ctx ? this.ctx.currentTime : 0);
        v.osc.stop();
      } catch (_) {}
    }
    this.activeVoices.clear();
  }

  update(song, currentTime, isPlaying) {
    if (!isPlaying || this.mode === 'mute' || !song || !song.audioEvents) return;
    if (this.mode === 'synth') this.init();

    const events = song.audioEvents;
    // Защита от зависания при большом прыжке без seek
    if (this.cursor < events.length && currentTime - events[this.cursor].time > 0.5) {
      this.seek(song, currentTime);
    }

    let dispatched = 0;
    const maxPerFrame = 450; // Лимит событий за кадр для Black MIDI без фризов

    while (this.cursor < events.length) {
      const ev = events[this.cursor];
      if (ev.time > currentTime) break;
      this.cursor++;

      if (ev.type === 'pc') {
        if (this.mode === 'webmidi' && this.midiOut) {
          this.midiOut.send([0xC0 | ev.ch, ev.key]);
        }
        continue;
      }

      if (ev.type === 'off') {
        if (this.mode === 'webmidi' && this.midiOut) {
          this.midiOut.send([0x80 | ev.ch, ev.key, 0]);
        }
        continue;
      }

      if (ev.type === 'on') {
        if (dispatched >= maxPerFrame) continue;
        // Порог 12 мс на клавишу, чтобы OmniMIDI и браузер не захлёбывались
        if (this.lastTrigger[ev.key] >= 0 && Math.abs(currentTime - this.lastTrigger[ev.key]) < 0.012) {
          continue;
        }
        this.lastTrigger[ev.key] = currentTime;
        dispatched++;

        if (this.mode === 'webmidi' && this.midiOut) {
          this.midiOut.send([0x90 | ev.ch, ev.key, ev.vel || 100]);
        } else if (this.mode === 'synth' && this.ctx) {
          const now = this.ctx.currentTime;
          const osc = this.ctx.createOscillator();
          const gain = this.ctx.createGain();
          osc.type = 'triangle';
          osc.frequency.value = 440 * Math.pow(2, (ev.key - 69) / 12);
          const vol = Math.min(0.04, ((ev.vel || 100) / 127) * 0.04);
          gain.gain.setValueAtTime(vol, now);
          gain.gain.exponentialRampToValueAtTime(0.0001, now + 0.35);
          osc.connect(gain);
          gain.connect(this.ctx.destination);
          const voice = { osc, gain };
          this.activeVoices.add(voice);
          osc.onended = () => this.activeVoices.delete(voice);
          osc.start(now);
          osc.stop(now + 0.36);
        }
      }
    }
  }
}

// ================= 4. WEBGL2 INSTANCED RENDERER =================
const CH_COLORS = [
  [0.25,0.65,1.0,1],[1.0,0.35,0.45,1],[0.30,0.90,0.50,1],[1.0,0.80,0.25,1],
  [0.75,0.40,1.0,1],[0.25,0.90,0.90,1],[1.0,0.55,0.20,1],[0.95,0.45,0.80,1],
  [0.45,0.75,1.0,1],[0.60,0.95,0.35,1],[1.0,0.45,0.60,1],[0.40,0.50,1.0,1],
  [0.95,0.70,0.40,1],[0.35,0.85,0.70,1],[0.85,0.50,0.95,1],[0.80,0.85,0.95,1]
];

const canvas = document.getElementById('glcanvas');
const gl = canvas.getContext('webgl2', { antialias: false, alpha: false, preserveDrawingBuffer: true });

function compileProg(vsSrc, fsSrc) {
  const vs = gl.createShader(gl.VERTEX_SHADER); gl.shaderSource(vs, vsSrc); gl.compileShader(vs);
  const fs = gl.createShader(gl.FRAGMENT_SHADER); gl.shaderSource(fs, fsSrc); gl.compileShader(fs);
  const p = gl.createProgram(); gl.attachShader(p, vs); gl.attachShader(p, fs); gl.linkProgram(p);
  return p;
}

const progNote = compileProg(NOTE_VS, NOTE_FS);
const progPiano = compileProg(NOTE_VS, PIANO_FS);
const progPart = compileProg(NOTE_VS, PARTICLE_FS);

const quadVBO = gl.createBuffer();
gl.bindBuffer(gl.ARRAY_BUFFER, quadVBO);
gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([0,0, 1,0, 1,1, 0,0, 1,1, 0,1]), gl.STATIC_DRAW);

const instData = new Float32Array(600000 * 8);
const instVBO = gl.createBuffer();
gl.bindBuffer(gl.ARRAY_BUFFER, instVBO);
gl.bufferData(gl.ARRAY_BUFFER, instData.byteLength, gl.DYNAMIC_DRAW);

const vao = gl.createVertexArray();
gl.bindVertexArray(vao);
gl.bindBuffer(gl.ARRAY_BUFFER, quadVBO);
gl.enableVertexAttribArray(0); gl.vertexAttribPointer(0, 2, gl.FLOAT, false, 0, 0);
gl.bindBuffer(gl.ARRAY_BUFFER, instVBO);
gl.enableVertexAttribArray(1); gl.vertexAttribPointer(1, 4, gl.FLOAT, false, 32, 0); gl.vertexAttribDivisor(1, 1);
gl.enableVertexAttribArray(2); gl.vertexAttribPointer(2, 4, gl.FLOAT, false, 32, 16); gl.vertexAttribDivisor(2, 1);

let song = generateBlackMidiDemo(), isPlaying = false, currentTime = 0, lastFrame = performance.now(), fpsSmooth = 60;
const keyPressAnim = new Float32Array(128), particles = [], audio = new WebAudioSynth();

function lowerBound(arr, time) {
  let lo = 0, hi = arr.length;
  while (lo < hi) { const mid = (lo + hi) >>> 1; if (arr[mid].end < time) lo = mid + 1; else hi = mid; }
  return lo;
}

function render(now) {
  const dt = Math.min((now - lastFrame) / 1000, 0.1);
  lastFrame = now;
  if (dt > 0) fpsSmooth = fpsSmooth * 0.9 + (1 / dt) * 0.1;
  if (canvas.width !== canvas.clientWidth || canvas.height !== canvas.clientHeight) {
    canvas.width = canvas.clientWidth; canvas.height = canvas.clientHeight;
    gl.viewport(0, 0, canvas.width, canvas.height);
  }

  const W = canvas.width, H = canvas.height;
  const speed = parseFloat(document.getElementById('opt-speed').value);
  const maxBatch = parseInt(document.getElementById('opt-batch').value);
  const mode = document.getElementById('render-mode').value;
  const isEmbers = document.getElementById('opt-embers').checked;
  const is3D = document.getElementById('opt-3d').checked;
  const isPFA = document.getElementById('opt-pfa').checked;
  const isGlow = document.getElementById('opt-glow').checked;
  const isParticles = document.getElementById('opt-particles').checked;
  const isRounded = document.getElementById('opt-rounded').checked;
  const barSine = document.getElementById('opt-bar').value === 'sine' ? 1 : 0;

  if (isPlaying) {
    currentTime += dt;
    audio.update(song, currentTime, true);
    if (currentTime >= song.duration) {
      isPlaying = false;
      audio.allNotesOff();
      document.getElementById('btn-play').textContent = '▶ Play';
    }
  }

  document.getElementById('timeline-fill').style.width = Math.min(100, (currentTime / Math.max(0.1, song.duration)) * 100) + '%';
  const fmt = (s) => `${String(Math.floor(s/60)).padStart(2,'0')}:${String(Math.floor(s%60)).padStart(2,'0')}`;
  document.getElementById('time-label').textContent = `${fmt(currentTime)} / ${fmt(song.duration)}`;

  const pianoH = Math.max(70, Math.min(135, H * 0.14)), barH = barSine ? 18 : 8, playY = pianoH + barH;
  const visWindow = (Math.max(10, H - playY) / speed) * (is3D ? 4.2 : 1.0);
  const whiteW = W / 75.0, blackW = whiteW * 0.62;
  const keyX = new Float32Array(128), keyW = new Float32Array(128), isBlack = new Uint8Array(128);
  let wIdx = 0;
  for (let k = 0; k < 128; k++) {
    const b = [1,3,6,8,10].includes(k % 12);
    isBlack[k] = b ? 1 : 0;
    if (!b) { keyX[k] = wIdx * whiteW; keyW[k] = whiteW; wIdx++; }
    else { keyX[k] = wIdx * whiteW - blackW * 0.5; keyW[k] = blackW; }
  }

  let count = 0, activeHits = 0;
  const activeColors = new Array(128).fill(null);
  for (let k = 0; k < 128; k++) {
    const list = song.notesByKey[k];
    if (!list.length) continue;
    let idx = lowerBound(list, is3D ? currentTime - 0.35 : currentTime), lastMergedTop = -100;
    for (; idx < list.length; idx++) {
      const n = list[idx];
      if (n.start > currentTime + visWindow || count >= maxBatch) break;
      const y0 = playY + (is3D ? (n.start - currentTime) : Math.max(0, n.start - currentTime)) * speed;
      const y1 = playY + (n.end - currentTime) * speed;
      const h = Math.max(1.0, y1 - y0);
      const col = isEmbers ? [0.35, 0.78, 1.0, 1.0] : CH_COLORS[n.ch % 16];
      if (n.start <= currentTime && n.end >= currentTime) {
        activeColors[k] = col; activeHits++;
        if ((isParticles || isEmbers) && particles.length < 3000) {
          const rnd = ((k * 73 + Math.floor(currentTime * 1000)) % 100) / 100;
          particles.push({ x: keyX[k] + keyW[k] * 0.5, y: playY, vx: (rnd - 0.5) * 150, vy: 60 + rnd * 200, life: 0.45, col });
        }
      }
      if (mode !== 'fast' && y0 < lastMergedTop && h <= 2.0 && count > 0) {
        const prevOff = (count - 1) * 8;
        const newTop = Math.max(instData[prevOff + 1] + instData[prevOff + 3], y0 + h);
        instData[prevOff + 3] = newTop - instData[prevOff + 1]; lastMergedTop = newTop;
        continue;
      }
      const off = count * 8;
      instData.set([keyX[k] + 0.5, y0, Math.max(1.0, keyW[k] - 1.0), h, col[0], col[1], col[2], col[3]], off);
      count++; lastMergedTop = y0 + h;
    }
  }

  document.getElementById('stats').textContent = `FPS: ${Math.round(fpsSmooth)} | Batch: ${count.toLocaleString()} / ${song.totalNotes.toLocaleString()}`;
  gl.enable(gl.BLEND); gl.blendFunc(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA);
  gl.clearColor(isEmbers ? 0.02 : 0.047, isEmbers ? 0.025 : 0.055, isEmbers ? 0.04 : 0.075, 1.0);
  gl.clear(gl.COLOR_BUFFER_BIT);
  gl.bindVertexArray(vao);

  if (count > 0) {
    gl.useProgram(progNote);
    gl.uniform2f(gl.getUniformLocation(progNote, 'u_res'), W, H);
    gl.uniform1i(gl.getUniformLocation(progNote, 'u_is_3d'), is3D ? 1 : 0);
    gl.uniform1f(gl.getUniformLocation(progNote, 'u_piano_top'), playY);
    let flags = (isGlow && mode !== 'fast' ? 1 : 0) | (isRounded && mode !== 'fast' ? 2 : 0) | (isEmbers ? 4 : 0) | (isPFA ? 8 : 0);
    gl.uniform1i(gl.getUniformLocation(progNote, 'u_flags'), flags);
    gl.bindBuffer(gl.ARRAY_BUFFER, instVBO);
    gl.bufferSubData(gl.ARRAY_BUFFER, 0, instData.subarray(0, count * 8));
    gl.drawArraysInstanced(gl.TRIANGLES, 0, 6, count);
  }

  if (particles.length > 0) {
    const grav = (mode === 'physx') ? -320 : -80;
    let pCount = 0;
    for (let i = particles.length - 1; i >= 0; i--) {
      const p = particles[i]; p.life -= dt;
      if (p.life <= 0) { particles.splice(i, 1); continue; }
      p.vy += grav * dt; p.x += p.vx * dt; p.y += p.vy * dt;
      instData.set([p.x - 3, p.y - 3, 6, 6, p.col[0], p.col[1], p.col[2], p.life / 0.45], pCount * 8);
      pCount++;
    }
    if (pCount > 0) {
      gl.blendFunc(gl.SRC_ALPHA, gl.ONE);
      gl.useProgram(progPart);
      gl.uniform2f(gl.getUniformLocation(progPart, 'u_res'), W, H);
      gl.uniform1i(gl.getUniformLocation(progPart, 'u_is_3d'), 0);
      gl.bindBuffer(gl.ARRAY_BUFFER, instVBO);
      gl.bufferSubData(gl.ARRAY_BUFFER, 0, instData.subarray(0, pCount * 8));
      gl.drawArraysInstanced(gl.TRIANGLES, 0, 6, pCount);
      gl.blendFunc(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA);
    }
  }

  gl.useProgram(progPiano);
  gl.uniform2f(gl.getUniformLocation(progPiano, 'u_res'), W, H);
  gl.uniform1i(gl.getUniformLocation(progPiano, 'u_is_3d'), 0);
  gl.uniform1i(gl.getUniformLocation(progPiano, 'u_bar_sine'), barSine);
  gl.uniform1f(gl.getUniformLocation(progPiano, 'u_time'), currentTime);
  gl.uniform1f(gl.getUniformLocation(progPiano, 'u_density'), Math.min(1.0, activeHits / 40.0));

  let wCount = 0;
  for (let k = 0; k < 128; k++) {
    keyPressAnim[k] += ((activeColors[k] ? 1.0 : 0.0) - keyPressAnim[k]) * Math.min(1, dt * 28);
    if (!isBlack[k]) {
      const c = activeColors[k] || [0.94, 0.95, 0.97, 1.0];
      instData.set([keyX[k], -keyPressAnim[k] * 3.5, whiteW - 0.8, pianoH, c[0], c[1], c[2], 1.0], wCount * 8);
      wCount++;
    }
  }
  gl.uniform1i(gl.getUniformLocation(progPiano, 'u_pass_mode'), 0);
  gl.bindBuffer(gl.ARRAY_BUFFER, instVBO);
  gl.bufferSubData(gl.ARRAY_BUFFER, 0, instData.subarray(0, wCount * 8));
  gl.drawArraysInstanced(gl.TRIANGLES, 0, 6, wCount);

  let bCount = 0;
  for (let k = 0; k < 128; k++) {
    if (isBlack[k]) {
      const c = activeColors[k] || [0.11, 0.12, 0.15, 1.0];
      instData.set([keyX[k], pianoH * 0.36 - keyPressAnim[k] * 2.5, blackW, pianoH * 0.64, c[0], c[1], c[2], 1.0], bCount * 8);
      bCount++;
    }
  }
  gl.uniform1i(gl.getUniformLocation(progPiano, 'u_pass_mode'), 1);
  gl.bufferSubData(gl.ARRAY_BUFFER, 0, instData.subarray(0, bCount * 8));
  gl.drawArraysInstanced(gl.TRIANGLES, 0, 6, bCount);

  instData.set([0, pianoH, W, barH, 0.537, 0.812, 0.941, 1.0]);
  gl.uniform1i(gl.getUniformLocation(progPiano, 'u_pass_mode'), 2);
  gl.bufferSubData(gl.ARRAY_BUFFER, 0, instData.subarray(0, 8));
  gl.drawArraysInstanced(gl.TRIANGLES, 0, 6, 1);

  requestAnimationFrame(render);
}
requestAnimationFrame(render);

const settingsWin = document.getElementById('settings-win');
const btnSettings = document.getElementById('btn-settings');
btnSettings.onclick = () => { settingsWin.classList.toggle('hidden'); btnSettings.classList.toggle('active', !settingsWin.classList.contains('hidden')); };
document.getElementById('btn-close-settings').onclick = () => { settingsWin.classList.add('hidden'); btnSettings.classList.remove('active'); };

let dragOff = null;
document.getElementById('settings-header').onmousedown = (e) => { dragOff = { x: e.clientX - settingsWin.offsetLeft, y: e.clientY - settingsWin.offsetTop }; };
window.onmousemove = (e) => { if (!dragOff) return; settingsWin.style.left = (e.clientX - dragOff.x) + 'px'; settingsWin.style.top = Math.max(46, e.clientY - dragOff.y) + 'px'; settingsWin.style.right = 'auto'; };
window.onmouseup = () => dragOff = null;

function seekTo(sec) {
  currentTime = Math.max(0, Math.min(song.duration, sec));
  audio.seek(song, currentTime);
}

document.getElementById('btn-play').onclick = () => {
  isPlaying = !isPlaying;
  if (isPlaying) {
    audio.init();
    audio.seek(song, currentTime);
  } else {
    audio.allNotesOff();
  }
  document.getElementById('btn-play').textContent = isPlaying ? '⏸ Pause' : '▶ Play';
};

document.getElementById('btn-stop').onclick = () => {
  isPlaying = false;
  seekTo(0);
  document.getElementById('btn-play').textContent = '▶ Play';
};

document.getElementById('btn-demo').onclick = () => {
  song = generateBlackMidiDemo();
  seekTo(0);
  isPlaying = true;
  document.getElementById('btn-play').textContent = '⏸ Pause';
};

document.getElementById('btn-open').onclick = () => document.getElementById('file-input').click();
document.getElementById('file-input').onchange = async (e) => {
  const file = e.target.files[0]; if (!file) return;
  song = parseMidi(await file.arrayBuffer());
  seekTo(0);
  isPlaying = true;
  document.getElementById('btn-play').textContent = '⏸ Pause';
};

document.getElementById('timeline').onclick = (e) => {
  const r = e.currentTarget.getBoundingClientRect();
  seekTo(((e.clientX - r.left) / r.width) * song.duration);
};

document.getElementById('opt-speed').oninput = (e) => document.getElementById('val-speed').textContent = e.target.value;
document.getElementById('opt-batch').oninput = (e) => document.getElementById('val-batch').textContent = Math.round(e.target.value/1000) + 'k';
document.getElementById('opt-embers').onchange = (e) => {
  if (e.target.checked) {
    document.getElementById('opt-glow').checked = true; document.getElementById('opt-particles').checked = true;
    document.getElementById('opt-rounded').checked = true; document.getElementById('opt-pfa').checked = false;
  }
};
document.getElementById('opt-pfa').onchange = (e) => { if (e.target.checked) document.getElementById('opt-embers').checked = false; };

document.querySelectorAll('input[name="audio"]').forEach(r => {
  r.onchange = async (e) => {
    audio.allNotesOff();
    audio.mode = e.target.value;
    audio.seek(song, currentTime);
    document.getElementById('webmidi-row').style.display = (audio.mode === 'webmidi') ? 'flex' : 'none';
    if (audio.mode === 'webmidi' && navigator.requestMIDIAccess) {
      const access = await navigator.requestMIDIAccess();
      const sel = document.getElementById('midi-ports'); sel.innerHTML = '';
      const outputs = Array.from(access.outputs.values());
      outputs.forEach((out, i) => { const opt = document.createElement('option'); opt.value = i; opt.textContent = out.name; sel.appendChild(opt); });
      if (outputs.length > 0) audio.midiOut = outputs[0];
      sel.onchange = () => {
        audio.allNotesOff();
        audio.midiOut = outputs[sel.value];
        audio.seek(song, currentTime);
      };
    }
  };
});

window.onkeydown = (e) => {
  if (e.code === 'Space') { e.preventDefault(); document.getElementById('btn-play').click(); }
  if (e.code === 'Tab') { e.preventDefault(); btnSettings.click(); }
  if (e.code === 'ArrowRight') seekTo(currentTime + 5);
  if (e.code === 'ArrowLeft') seekTo(currentTime - 5);
};

let mediaRecorder = null;
document.getElementById('btn-record').onclick = () => {
  const btn = document.getElementById('btn-record'), status = document.getElementById('rec-status');
  if (mediaRecorder && mediaRecorder.state === 'recording') { mediaRecorder.stop(); btn.textContent = '🎬 Record WebM Video'; return; }
  const stream = canvas.captureStream(60);
  mediaRecorder = new MediaRecorder(stream, { mimeType: 'video/webm;codecs=vp9' });
  const chunks = [];
  mediaRecorder.ondataavailable = (e) => chunks.push(e.data);
  mediaRecorder.onstop = () => {
    const a = document.createElement('a');
    a.href = URL.createObjectURL(new Blob(chunks, { type: 'video/webm' }));
    a.download = 'sky_fx_web_render.webm'; a.click();
    status.textContent = 'Saved sky_fx_web_render.webm!';
  };
  mediaRecorder.start(); btn.textContent = '⏹ Stop Recording'; status.textContent = 'Recording 60 FPS WebM...';
};
