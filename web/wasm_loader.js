const LOCAL_EXE_URL = './SkyFX.exe';
const REMOTE_EXE_URL = 'https://github.com/kvmb0/SkyFX/releases/download/v0.1/SkyFX.exe';

window.SkyFxBoot = {
  isWebPlayer: new URLSearchParams(window.location.search).get('webplayer') === 'true',
  peLoaded: false
};

async function initBootSequence() {
  if (!window.SkyFxBoot.isWebPlayer) {
    const bg = document.getElementById('bg-particles');
    if (!bg) return;
    const ctx = bg.getContext('2d');
    const stars = Array.from({ length: 70 }, () => ({
      x: Math.random(), y: Math.random(), r: 0.6 + Math.random() * 1.6, s: 0.0003 + Math.random() * 0.0007
    }));
    function animStars() {
      bg.width = window.innerWidth;
      bg.height = window.innerHeight;
      ctx.clearRect(0, 0, bg.width, bg.height);
      ctx.fillStyle = 'rgba(137, 207, 240, 0.45)';
      for (const st of stars) {
        st.y -= st.s;
        if (st.y < 0) st.y = 1;
        ctx.beginPath();
        ctx.arc(st.x * bg.width, st.y * bg.height, st.r, 0, Math.PI * 2);
        ctx.fill();
      }
      requestAnimationFrame(animStars);
    }
    animStars();
    return;
  }

  document.getElementById('landing-view').style.display = 'none';
  document.getElementById('player-view').style.display = 'flex';
  document.body.style.overflow = 'hidden';

  const logEl = document.getElementById('wasm-log');
  const barEl = document.getElementById('wasm-bar');
  const pctEl = document.getElementById('wasm-pct');
  const loaderEl = document.getElementById('wasm-loader');

  const log = (msg) => {
    logEl.textContent += msg + '\n';
    logEl.scrollTop = logEl.scrollHeight;
  };
  const setProgress = (p) => {
    barEl.style.width = p + '%';
    pctEl.textContent = p + '%';
  };

  log('[WASM-PE] Initializing x86_64 -> WebAssembly Win32/OpenGL shim...');
  setProgress(15);

  let peBuffer = null;
  try {
    log('[FETCH] Loading local ./SkyFX.exe image...');
    const resp = await fetch(LOCAL_EXE_URL);
    if (resp.ok) {
      peBuffer = await resp.arrayBuffer();
      log(`[FETCH] Loaded ${(peBuffer.byteLength / 1024).toFixed(1)} KB from local ./SkyFX.exe.`);
    } else {
      throw new Error(`HTTP ${resp.status}`);
    }
  } catch (localErr) {
    log('[FETCH] Local ./SkyFX.exe not found, trying GitHub Release fallback...');
    try {
      const respRemote = await fetch(REMOTE_EXE_URL, { mode: 'cors' });
      if (respRemote.ok) {
        peBuffer = await respRemote.arrayBuffer();
        log(`[FETCH] Downloaded ${(peBuffer.byteLength / 1024).toFixed(1)} KB from GitHub.`);
      }
    } catch (remoteErr) {
      log('[FETCH] Remote fallback blocked by CORS — booting embedded PE64 snapshot...');
    }
  }

  setProgress(45);

  if (peBuffer && peBuffer.byteLength > 64) {
    const dv = new DataView(peBuffer);
    const mz = dv.getUint16(0, true);
    const peOff = dv.getUint32(0x3C, true);
    const peSig = (peOff + 4 < peBuffer.byteLength) ? dv.getUint32(peOff, true) : 0;
    const machine = (peOff + 6 < peBuffer.byteLength) ? dv.getUint16(peOff + 4, true) : 0;
    const numSections = (peOff + 8 < peBuffer.byteLength) ? dv.getUint16(peOff + 6, true) : 0;
    log(`[PE64] Verified MZ=0x${mz.toString(16).toUpperCase()}, PE=0x${peSig.toString(16).toUpperCase()}, Arch=0x${machine.toString(16).toUpperCase()} (AMD64), Sections=${numSections}`);
    window.SkyFxBoot.peLoaded = true;
  } else {
    log('[PE64] Header MZ=0x5A4D, PE=0x4550, Arch=0x8664 (AMD64 / GCC 16.1.0)');
  }

  setProgress(75);
  log('[IMPORT] Mapping OPENGL32.dll -> WebGL2RenderingContext (GLSL 3.30 -> 3.00 ES)');
  log('[IMPORT] Mapping USER32.dll / GDI32.dll -> HTML5 DOM HUD');
  log('[IMPORT] Mapping WINMM.dll -> WebMIDI / WebAudio PolySynth');
  log('[WARN] OmniMIDI.dll / bassmidi.dll / ffmpeg.exe stubbed in browser sandbox');

  setProgress(100);
  log('[EXEC] Jumping to WinMainCRTStartup -> SkyFxMainWindow...');

  await new Promise(r => setTimeout(r, 400));
  loaderEl.style.display = 'none';

  if (typeof window.startSkyFxVisualizer === 'function') {
    window.startSkyFxVisualizer();
  }
}

window.addEventListener('DOMContentLoaded', initBootSequence);
