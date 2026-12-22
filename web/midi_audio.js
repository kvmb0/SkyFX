window.parseMidi = function(buffer) {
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
};

window.generateBlackMidiDemo = function() {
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
};

window.WebAudioSynth = class {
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

  seek(song, timeSec) {
    this.allNotesOff();
    this.lastTrigger.fill(-1);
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
        this.midiOut.send([0xB0 | ch, 123, 0]);
        this.midiOut.send([0xB0 | ch, 120, 0]);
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
    if (this.cursor < events.length && currentTime - events[this.cursor].time > 0.5) {
      this.seek(song, currentTime);
    }

    let dispatched = 0;
    const maxPerFrame = 450;

    while (this.cursor < events.length) {
      const ev = events[this.cursor];
      if (ev.time > currentTime) break;
      this.cursor++;

      if (ev.type === 'pc') {
        if (this.mode === 'webmidi' && this.midiOut) this.midiOut.send([0xC0 | ev.ch, ev.key]);
        continue;
      }
      if (ev.type === 'off') {
        if (this.mode === 'webmidi' && this.midiOut) this.midiOut.send([0x80 | ev.ch, ev.key, 0]);
        continue;
      }
      if (ev.type === 'on') {
        if (dispatched >= maxPerFrame) continue;
        if (this.lastTrigger[ev.key] >= 0 && Math.abs(currentTime - this.lastTrigger[ev.key]) < 0.012) continue;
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
};
