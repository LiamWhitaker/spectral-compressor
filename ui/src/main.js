import "./style.css";

// JUCE's JS side of the C++ <-> web bridge. CMake copies it into ui/juce/ at configure time.
import * as Juce from "../juce/index.js";

const slider = document.getElementById("slider");
const readout = document.getElementById("readout");

// Matches WebSliderRelay { "gain" } in PluginEditor.h
const gain = Juce.getSliderState("gain");

// Host/C++ -> UI: parameter changed (automation, preset load, etc.)
function refresh() {
  slider.value = gain.getNormalisedValue();
  const db = gain.properties.start + gain.getNormalisedValue() * (gain.properties.end - gain.properties.start);
  readout.textContent = db.toFixed(1) + " dB";
}
gain.valueChangedEvent.addListener(refresh);
gain.propertiesChangedEvent.addListener(refresh);

// UI -> C++: user moves the slider. Drag start/end lets the host record automation gestures.
slider.addEventListener("pointerdown", () => gain.sliderDragStarted());
slider.addEventListener("pointerup", () => gain.sliderDragEnded());
slider.addEventListener("input", () => {
  gain.setNormalisedValue(parseFloat(slider.value));
});

refresh();

// --- Level meter ------------------------------------------------------------
// A <canvas> is a blank bitmap you draw on with JavaScript (rectangles, lines, text).
// Unlike normal HTML elements, nothing on it is remembered: to animate, we clear it and
// redraw everything every frame. That's cheap, and ideal for fast-moving things like meters.
//
// Data flow: audio thread records peaks -> C++ timer sends {l, r} ~30x/sec ("levels" event)
// -> we store the newest values here -> requestAnimationFrame draws them every screen frame.
const canvas = document.getElementById("meter");
const ctx = canvas.getContext("2d");

const METER_W = 280, METER_H = 44; // CSS pixels
const BAR_H = 12, BAR_GAP = 4;
const DB_MIN = -60, DB_MAX = 12;   // matches the gain parameter's range
const FALL_DB_PER_SEC = 48;        // how fast bars fall back down
const HOLD_MS = 1000;              // how long the peak-hold tick stays before falling

// The canvas has its own pixel grid. Make it match the screen's real resolution (HiDPI),
// then scale the drawing context so we can keep thinking in CSS pixels.
const dpr = window.devicePixelRatio || 1;
canvas.width = METER_W * dpr;
canvas.height = METER_H * dpr;
canvas.style.width = METER_W + "px";
canvas.style.height = METER_H + "px";
ctx.scale(dpr, dpr);

const bars = [0, 1].map(() => ({ shown: DB_MIN, hold: DB_MIN, holdSince: 0 }));
const xFor = (db) => ((Math.min(DB_MAX, Math.max(DB_MIN, db)) - DB_MIN) / (DB_MAX - DB_MIN)) * METER_W;
const toDb = (lin) => Math.max(DB_MIN, 20 * Math.log10(Math.max(lin, 1e-6)));

// C++ -> UI: new peak levels. Rising is instant; falling is handled in draw().
window.__JUCE__.backend.addEventListener("levels", ({ l, r }) => {
  const now = performance.now();
  [l, r].forEach((lin, i) => {
    const db = toDb(lin), bar = bars[i];
    if (db > bar.shown) bar.shown = db;
    if (db > bar.hold) { bar.hold = db; bar.holdSince = now; }
  });
});

// Green -> yellow -> red, positioned along the full dB range.
const gradient = ctx.createLinearGradient(0, 0, METER_W, 0);
gradient.addColorStop(0, "#3ecf8e");
gradient.addColorStop(xFor(-12) / METER_W, "#3ecf8e");
gradient.addColorStop(xFor(-6) / METER_W, "#f5c542");
gradient.addColorStop(xFor(0) / METER_W, "#ff5c5c");

let lastFrame = performance.now();
function drawMeter(now) {
  const dt = (now - lastFrame) / 1000;
  lastFrame = now;

  ctx.clearRect(0, 0, METER_W, METER_H);

  bars.forEach((bar, i) => {
    bar.shown = Math.max(DB_MIN, bar.shown - FALL_DB_PER_SEC * dt);
    if (now - bar.holdSince > HOLD_MS) bar.hold = Math.max(bar.shown, bar.hold - FALL_DB_PER_SEC * dt);

    const y = i * (BAR_H + BAR_GAP);
    ctx.fillStyle = "#1f2230";                          // empty track
    ctx.fillRect(0, y, METER_W, BAR_H);
    ctx.fillStyle = gradient;                           // level
    ctx.fillRect(0, y, xFor(bar.shown), BAR_H);
    if (bar.hold > DB_MIN) {                            // peak-hold tick
      ctx.fillStyle = "#e8e9ec";
      ctx.fillRect(Math.min(METER_W - 2, xFor(bar.hold)), y, 2, BAR_H);
    }
  });

  // Scale: faint 0 dB line through the bars, plus labelled ticks underneath.
  ctx.fillStyle = "rgba(255,255,255,0.25)";
  ctx.fillRect(xFor(0), 0, 1, BAR_H * 2 + BAR_GAP);
  ctx.fillStyle = "#8b90a0";
  ctx.font = "10px system-ui, sans-serif";
  ctx.textAlign = "center";
  for (const db of [-48, -24, -12, -6, 0]) {
    ctx.fillRect(xFor(db), BAR_H * 2 + BAR_GAP + 2, 1, 3);
    ctx.fillText(db, xFor(db), METER_H - 2);
  }

  requestAnimationFrame(drawMeter);
}
requestAnimationFrame(drawMeter);

// --- Keyboard passthrough ---------------------------------------------------
// The web view keeps keyboard focus, so the host (Ableton) never sees keys pressed
// while it's focused. When this is on we swallow each key here and hand it to C++
// (forwardKey in PluginEditor.cpp), which re-posts it to the host's window.
const forwardKey = Juce.getNativeFunction("forwardKey");
const keysBtn = document.getElementById("keys");

let passKeys = true; // default: on
try { passKeys = localStorage.getItem("passKeys") !== "0"; } catch {}

function renderKeysBtn() {
  keysBtn.textContent = "Keys to host: " + (passKeys ? "ON" : "OFF");
  keysBtn.classList.toggle("on", passKeys);
}
keysBtn.addEventListener("click", () => {
  passKeys = !passKeys;
  try { localStorage.setItem("passKeys", passKeys ? "1" : "0"); } catch {}
  renderKeysBtn();
  keysBtn.blur(); // so Space doesn't re-press the button
});
renderKeysBtn();

function relayKey(e) {
  if (!passKeys || e.isComposing) return;
  // Keep normal typing working if the UI ever gets text fields.
  if (e.target.matches?.("input:not([type=range]), textarea, [contenteditable]")) return;
  e.preventDefault();
  forwardKey({
    type: e.type === "keydown" ? "down" : "up",
    keyCode: e.keyCode, // matches Windows virtual-key codes (Space = 32, etc.)
    repeat: e.repeat,
    alt: e.altKey,
  });
}
// Capture phase so we see the key before any element handles it.
window.addEventListener("keydown", relayKey, true);
window.addEventListener("keyup", relayKey, true);
