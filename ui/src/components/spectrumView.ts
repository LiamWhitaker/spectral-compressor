// The spectrum display: what the compressor is doing, band by band.
//
//   createSpectrumView({ parent, host })
//
// - Input bars (dim) with output bars (bright) drawn over them. The gap between the two is how
//   much that band is being ducked.
// - The sidechain as an outline hanging from the top, upside down: silence sits along the top
//   edge, and the louder the sidechain is in a band, the further its line comes down towards
//   the bars, so the vocal visibly "pushes down" on the music it ducks.
//
// Frequency runs left to right on a log scale (the bands are log-spaced, so every bar is the
// same width). For the bars, level in dB runs bottom to top; for the sidechain, top to bottom.
import "./spectrumView.css";
import type { Host, SpectrumPayload } from "../bridge/types";
import { dbToFraction } from "../model/decibels";
import { createMeterModel, type MeterModel } from "../model/meterModel";
import { bandEdges, hzToFraction } from "../model/spectrumScale";
import { cssVar, setUpCanvas } from "./canvas";

const WIDTH = 900; // CSS pixels
const HEIGHT = 280;
const LEFT = 34; // room for dB labels
const BOTTOM = 18; // room for frequency labels
const PLOT_W = WIDTH - LEFT;
const PLOT_H = HEIGHT - BOTTOM;

// Levels are average power per FFT bin, which sits well below peak levels, hence the deep range.
const MIN_DB = -90;
const MAX_DB = 0;
const DB_LINES = [-72, -48, -24];
const HZ_LINES = [50, 100, 200, 500, 1000, 2000, 5000, 10000];
const HZ_LABELS: Record<number, string> = { 100: "100", 1000: "1k", 10000: "10k" };

// How fast the bars fall back after a peak. Fast enough to follow a vocal, slow enough to read.
const FALL_DB_PER_SEC = 60;

export interface SpectrumViewOptions {
  parent: HTMLElement;
  host: Pick<Host, "onSpectrum">;
}

interface Colors {
  background: string;
  grid: string;
  label: string;
  input: string;
  output: string;
  sidechain: string;
}

// Smoothing per signal, one model "channel" per band. The meter model works in linear peaks.
interface Ballistics {
  input: MeterModel;
  output: MeterModel;
  sidechain: MeterModel;
}

export function createSpectrumView({ parent, host }: SpectrumViewOptions) {
  // --- DOM ---
  const root = document.createElement("div");
  root.className = "spectrum-view";
  const canvas = document.createElement("canvas");
  canvas.setAttribute("role", "img");
  canvas.setAttribute(
    "aria-label",
    "Spectrum: input and output level per band, with the sidechain as an outline from the top",
  );
  root.append(canvas);
  parent.append(root);
  const ctx = setUpCanvas(canvas, WIDTH, HEIGHT);

  // --- Data in ---
  let centres: number[] = [];
  let edgesX: number[] = []; // bar edges in canvas x, one more than there are bands
  let ballistics: Ballistics | null = null;

  const toLinear = (db: number) => 10 ** (db / 20);
  const newBallistics = (bands: number): Ballistics => ({
    input: createMeterModel({ channels: bands, fallDbPerSec: FALL_DB_PER_SEC }),
    output: createMeterModel({ channels: bands, fallDbPerSec: FALL_DB_PER_SEC }),
    sidechain: createMeterModel({ channels: bands, fallDbPerSec: FALL_DB_PER_SEC }),
  });

  function receive(spectrum: SpectrumPayload): void {
    // The layout only changes when the plugin is re-prepared (e.g. a new sample rate).
    if (!ballistics || !sameNumbers(spectrum.centres, centres)) {
      centres = spectrum.centres.slice();
      edgesX = bandEdges(centres).map((hz) => LEFT + hzToFraction(hz) * PLOT_W);
      ballistics = newBallistics(centres.length);
    }
    const now = performance.now();
    ballistics.input.push(spectrum.input.map(toLinear), now);
    ballistics.output.push(spectrum.output.map(toLinear), now);
    ballistics.sidechain.push(spectrum.sidechain.map(toLinear), now);
  }
  const unsubscribe = host.onSpectrum(receive);

  // --- Drawing ---
  let colors: Colors | null = null;
  const readColors = (): Colors => ({
    background: cssVar(canvas, "--spectrum-background", "#11132f"),
    grid: cssVar(canvas, "--spectrum-grid", "rgba(255,255,255,0.08)"),
    label: cssVar(canvas, "--text-dim", "#8b90a0"),
    input: cssVar(canvas, "--spectrum-input", "rgba(255,255,255,0.22)"),
    output: cssVar(canvas, "--spectrum-output", "#5b8cff"),
    sidechain: cssVar(canvas, "--spectrum-sidechain", "#f5c542"),
  });

  const yFor = (db: number) => PLOT_H - dbToFraction(db, MIN_DB, MAX_DB) * PLOT_H;

  function drawGrid(c: Colors): void {
    ctx.fillStyle = c.background;
    ctx.fillRect(LEFT, 0, PLOT_W, PLOT_H);

    ctx.fillStyle = c.grid;
    for (const hz of HZ_LINES) ctx.fillRect(LEFT + hzToFraction(hz) * PLOT_W, 0, 1, PLOT_H);
    for (const db of DB_LINES) ctx.fillRect(LEFT, yFor(db), PLOT_W, 1);

    ctx.fillStyle = c.label;
    ctx.font = "10px system-ui, sans-serif";
    ctx.textAlign = "right";
    ctx.textBaseline = "middle";
    for (const db of DB_LINES) ctx.fillText(String(db), LEFT - 6, yFor(db));
    ctx.textAlign = "center";
    ctx.textBaseline = "alphabetic";
    for (const [hz, label] of Object.entries(HZ_LABELS))
      ctx.fillText(label, LEFT + hzToFraction(Number(hz)) * PLOT_W, HEIGHT - 4);
  }

  function drawBars(levels: MeterModel, color: string): void {
    ctx.fillStyle = color;
    levels.channels.forEach((band, i) => {
      const x0 = edgesX[i] ?? 0;
      const x1 = edgesX[i + 1] ?? x0;
      const y = yFor(band.level);
      // 1px gap between bars so they read as separate bands.
      ctx.fillRect(x0, y, Math.max(1, x1 - x0 - 1), PLOT_H - y);
    });
  }

  // A stepped line across the bands, flat over each band and vertical between them, drawn
  // upside down: the dB scale is mirrored so silence is at the top and louder is lower.
  function drawInvertedOutline(levels: MeterModel, color: string): void {
    ctx.strokeStyle = color;
    ctx.lineWidth = 2;
    ctx.lineJoin = "round";
    ctx.beginPath();
    levels.channels.forEach((band, i) => {
      const x0 = edgesX[i] ?? 0;
      const x1 = edgesX[i + 1] ?? x0;
      const y = Math.max(1, PLOT_H - yFor(band.level)); // silence: a line along the top
      if (i === 0) ctx.moveTo(x0, y);
      else ctx.lineTo(x0, y);
      ctx.lineTo(x1, y);
    });
    ctx.stroke();
  }

  let frameId = 0;
  function draw(now: number): void {
    colors ??= readColors();
    ctx.clearRect(0, 0, WIDTH, HEIGHT);
    drawGrid(colors);

    if (ballistics) {
      ballistics.input.advance(now);
      ballistics.output.advance(now);
      ballistics.sidechain.advance(now);

      ctx.save();
      ctx.beginPath();
      ctx.rect(LEFT, 0, PLOT_W, PLOT_H); // keep everything inside the plot
      ctx.clip();
      drawBars(ballistics.input, colors.input);
      drawBars(ballistics.output, colors.output);
      drawInvertedOutline(ballistics.sidechain, colors.sidechain);
      ctx.restore();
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

function sameNumbers(a: readonly number[], b: readonly number[]): boolean {
  return a.length === b.length && a.every((value, i) => value === b[i]);
}
