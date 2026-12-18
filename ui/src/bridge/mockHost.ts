// A stand-in for the real host (host.ts) implementing the same `Host` interface, used when the
// page is opened in a normal browser tab (e.g. http://localhost:5173 in Chrome) instead of
// inside the plugin. It lets you work on the UI without Ableton: the gain slider works, and the
// meters show fake audio that follows the gain.
import type {
  Host,
  LevelsPayload,
  MeterSource,
  Parameter,
  ParameterName,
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

  return {
    parameter,
    onLevels,
    forwardKey: (key) => console.debug("[mock host] forwardKey", key),
  };
}
