// A reusable stereo level meter. Create as many as you like, each showing a different signal:
//
//   createLevelMeter({ parent, host, source: "input",  label: "In",  range })
//   createLevelMeter({ parent, host, source: "output", label: "Out", range })
//
// `source` is the name of a metering point (what C++ sends in its "levels" event).
// `range` is { min, max } in dB, or a function returning one (use a function if the range can
// still change after startup, as a parameter's range does).
//
// This file is only about drawing. The behavior (falloff, peak hold) is in model/meterModel.ts.
//
// A <canvas> is a blank bitmap drawn on with JavaScript. It remembers nothing between frames,
// so each frame we clear it and redraw everything - cheap, and ideal for fast-moving visuals.
import "./levelMeter.css";
import type { Host, MeterSource, Range } from "../bridge/types";
import { dbToFraction } from "../model/decibels";
import { createMeterModel } from "../model/meterModel";

const WIDTH = 280; // CSS pixels
const BAR_H = 12;
const BAR_GAP = 4;
const SCALE_H = 16; // room under the bars for tick labels
const TICKS_DB = [-48, -24, -12, -6, 0];
const CHANNELS = 2;
const BARS_H = CHANNELS * BAR_H + (CHANNELS - 1) * BAR_GAP;
const HEIGHT = BARS_H + SCALE_H;

export interface LevelMeterOptions {
  parent: HTMLElement;
  host: Pick<Host, "onLevels">;
  source: MeterSource;
  label: string;
  range: Range | (() => Range);
}

interface Colors {
  track: string;
  ok: string;
  warn: string;
  clip: string;
  hold: string;
  dim: string;
}

export function createLevelMeter({ parent, host, source, label, range }: LevelMeterOptions) {
  const getRange = typeof range === "function" ? range : () => range;
  const model = createMeterModel({ channels: CHANNELS });

  // --- DOM ---
  const root = document.createElement("div");
  root.className = "level-meter";
  const title = document.createElement("span");
  title.className = "level-meter__label";
  title.textContent = label;
  const canvas = document.createElement("canvas");
  root.append(title, canvas);
  parent.append(root);

  // The canvas has its own pixel grid. Match the screen's real resolution (HiDPI), then scale
  // the drawing context so we can keep thinking in CSS pixels.
  const dpr = window.devicePixelRatio || 1;
  canvas.width = WIDTH * dpr;
  canvas.height = HEIGHT * dpr;
  canvas.style.width = `${WIDTH}px`;
  canvas.style.height = `${HEIGHT}px`;
  const ctx = get2dContext(canvas);
  ctx.scale(dpr, dpr);

  // --- Data in ---
  const unsubscribe = host.onLevels(source, ({ l, r }) => model.push([l, r], performance.now()));

  // --- Colors: read from CSS variables (see styles/base.css), with fallbacks ---
  let colors: Colors | null = null;
  function readColors(): Colors {
    const css = getComputedStyle(canvas);
    const get = (name: string, fallback: string) => css.getPropertyValue(name).trim() || fallback;
    return {
      track: get("--meter-track", "#1f2230"),
      ok: get("--meter-ok", "#3ecf8e"),
      warn: get("--meter-warn", "#f5c542"),
      clip: get("--meter-clip", "#ff5c5c"),
      hold: get("--text", "#e8e9ec"),
      dim: get("--text-dim", "#8b90a0"),
    };
  }

  // The gradient is positioned along the dB range, so rebuild it if the range changes.
  let gradient: CanvasGradient | null = null;
  let gradientKey = "";
  function gradientFor(c: Colors, min: number, max: number): CanvasGradient {
    const key = `${min},${max}`;
    if (!gradient || key !== gradientKey) {
      gradientKey = key;
      gradient = ctx.createLinearGradient(0, 0, WIDTH, 0);
      gradient.addColorStop(0, c.ok);
      gradient.addColorStop(dbToFraction(-12, min, max), c.ok);
      gradient.addColorStop(dbToFraction(-6, min, max), c.warn);
      gradient.addColorStop(dbToFraction(0, min, max), c.clip);
    }
    return gradient;
  }

  // --- Drawing ---
  let frameId = 0;
  function draw(now: number): void {
    colors ??= readColors();
    const c = colors;
    const { min, max } = getRange();
    const xFor = (db: number) => dbToFraction(db, min, max) * WIDTH;

    model.advance(now);
    ctx.clearRect(0, 0, WIDTH, HEIGHT);

    model.channels.forEach((ch, i) => {
      const y = i * (BAR_H + BAR_GAP);
      ctx.fillStyle = c.track;
      ctx.fillRect(0, y, WIDTH, BAR_H);
      ctx.fillStyle = gradientFor(c, min, max);
      ctx.fillRect(0, y, xFor(ch.level), BAR_H);
      if (ch.hold > min) {
        // peak-hold tick
        ctx.fillStyle = c.hold;
        ctx.fillRect(Math.min(WIDTH - 2, xFor(ch.hold)), y, 2, BAR_H);
      }
    });

    // Scale: faint 0 dB line through the bars, plus labelled ticks underneath.
    if (min < 0 && max > 0) {
      ctx.fillStyle = "rgba(255,255,255,0.25)";
      ctx.fillRect(xFor(0), 0, 1, BARS_H);
    }
    ctx.fillStyle = c.dim;
    ctx.font = "10px system-ui, sans-serif";
    ctx.textAlign = "center";
    for (const db of TICKS_DB.filter((tick) => tick >= min && tick <= max)) {
      ctx.fillRect(xFor(db), BARS_H + 2, 1, 3);
      ctx.fillText(String(db), xFor(db), HEIGHT - 2);
    }

    frameId = requestAnimationFrame(draw);
  }
  frameId = requestAnimationFrame(draw);

  return {
    element: root,
    dispose() {
      cancelAnimationFrame(frameId);
      unsubscribe();
      root.remove();
    },
  };
}

// Returns a non-null context, so the drawing code doesn't need a null check on every call.
function get2dContext(canvas: HTMLCanvasElement): CanvasRenderingContext2D {
  const ctx = canvas.getContext("2d");
  if (!ctx) throw new Error("Canvas 2D context unavailable");
  return ctx;
}
