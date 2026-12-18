// A stand-in for the real host (host.ts) implementing the same `Host` interface, used when the
// page is opened in a normal browser tab (e.g. http://localhost:5173 in Chrome) instead of
// inside the plugin. It lets you work on the UI without Ableton: the sliders work, and the
// meters and spectrum show fake audio that follows them.
import type {
  Host,
  LevelsPayload,
  MeterSource,
  Parameter,
  ParameterName,
  SpectrumPayload,
  StereoPeaks,
  Unsubscribe,
} from "./types";

// Same ranges and defaults as createLayout() in PluginProcessor.cpp. (The mock's sliders are
// linear; the real ones are skewed by JUCE.)
const PARAMETERS: Record<ParameterName, { min: number; max: number; initial: number }> = {
  threshold: { min: -60, max: 0, initial: -30 },
  ratio: { min: 1, max: 20, initial: 4 },
  attack: { min: 5, max: 200, initial: 20 },
  release: { min: 20, max: 1000, initial: 150 },
  scHighpass: { min: 20, max: 2000, initial: 100 },
  scLowpass: { min: 1000, max: 20000, initial: 10000 },
  gain: { min: -60, max: 12, initial: 0 },
};

export function createMockHost(): Host {
  console.info("[ui] Not running inside the plugin - using the mock host (fake data).");

  const parameters = new Map<ParameterName, Parameter>();

  function parameter(name: ParameterName): Parameter {
    const existing = parameters.get(name);
    if (existing) return existing;

    const { min, max, initial } = PARAMETERS[name];
    let normalised = (initial - min) / (max - min);
    const listeners = new Set<() => void>();

    const p: Parameter = {
      get range() {
        return { min, max };
      },
      get value() {
        return min + normalised * (max - min);
      },
      get normalised() {
        return normalised;
      },
      setNormalised(value) {
        normalised = value;
        for (const fn of listeners) fn();
      },
      beginGesture() {},
      endGesture() {},
      onChange(callback) {
        listeners.add(callback);
        return () => void listeners.delete(callback);
      },
    };
    parameters.set(name, p);
    return p;
  }

  // Fake audio: a wobbling input level, an output that is the input times the gain, and a
  // sidechain that comes and goes like a vocal.
  const levelListeners = new Map<MeterSource, Set<(peaks: StereoPeaks) => void>>();
  setInterval(() => {
    const t = performance.now() / 1000;
    const gain = 10 ** (parameter("gain").value / 20);
    const base = Math.abs(0.3 + 0.25 * Math.sin(t * 2.1) * Math.sin(t * 0.7));

    const input: StereoPeaks = { l: base, r: base * 0.85 };
    const output: StereoPeaks = { l: input.l * gain, r: input.r * gain };
    // A "vocal" on the sidechain: 2-second phrases separated by 1-second gaps.
    const singing = t % 3 < 2;
    const voice = singing ? 0.5 + 0.3 * Math.abs(Math.sin(t * 9)) : 0;
    const sidechain: StereoPeaks = { l: voice, r: voice };
    const payload: LevelsPayload = { input, output, sidechain };

    for (const [source, callbacks] of levelListeners)
      for (const callback of callbacks) callback(payload[source]);
  }, 1000 / 30);

  function onLevels(source: MeterSource, callback: (peaks: StereoPeaks) => void): Unsubscribe {
    const callbacks = levelListeners.get(source) ?? new Set();
    levelListeners.set(source, callbacks);
    callbacks.add(callback);
    return () => void callbacks.delete(callback);
  }

  // Fake spectrum: a music-like input, a "vocal" sidechain with formant humps that comes and
  // goes in phrases, and an output ducked using the real threshold/ratio/sidechain-range
  // sliders, so the display reacts to the controls just like in the plugin.
  const spectrumListeners = new Set<(spectrum: SpectrumPayload) => void>();
  const centres = mockBandCentres();
  setInterval(() => {
    const t = performance.now() / 1000;
    const singing = t % 3 < 2;
    const threshold = parameter("threshold").value;
    const slope = 1 - 1 / parameter("ratio").value;
    const highpass = parameter("scHighpass").value;
    const lowpass = parameter("scLowpass").value;

    const input = centres.map((hz, i) => {
      const tilt = -3.5 * Math.log2(hz / 100); // quieter towards the treble
      const flutter = 3 * Math.sin(t * 5 + i * 1.7) * Math.sin(t * 1.3 + i * 0.4);
      return -32 + tilt + flutter;
    });
    const sidechain = centres.map((hz) => {
      if (!singing) return -110;
      // Humps (in octaves) around a fundamental and three formants.
      const hump = (centre: number, width: number, level: number) =>
        level - 12 * (Math.log2(hz / centre) / width) ** 2;
      const wobble = 2 * Math.sin(t * 7);
      return Math.max(
        -110,
        hump(250, 0.5, -24 + wobble),
        hump(700, 0.4, -30 + wobble),
        hump(1200, 0.4, -33),
        hump(2600, 0.5, -38),
      );
    });
    const output = input.map((db, i) => {
      const hz = centres[i] ?? 0;
      const key = sidechain[i] ?? -110;
      const inRange = hz >= highpass && hz <= lowpass;
      return db - (inRange ? Math.max(0, key - threshold) * slope : 0);
    });

    const payload: SpectrumPayload = { centres, input, output, sidechain };
    for (const callback of spectrumListeners) callback(payload);
  }, 1000 / 30);

  function onSpectrum(callback: (spectrum: SpectrumPayload) => void): Unsubscribe {
    spectrumListeners.add(callback);
    return () => void spectrumListeners.delete(callback);
  }

  return {
    parameter,
    onLevels,
    onSpectrum,
    forwardKey: (key) => console.debug("[mock host] forwardKey", key),
  };
}

// Roughly what the plugin uses at 48 kHz: 1/6-octave bands, the lowest ones merged.
function mockBandCentres(): number[] {
  const centres: number[] = [];
  for (let hz = 70; hz < 22000; hz *= 2 ** (1 / 6)) centres.push(hz);
  return centres;
}
