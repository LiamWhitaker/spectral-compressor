// A stand-in for the real host (host.js) with the same interface, used when the page is opened
// in a normal browser tab (e.g. http://localhost:5173 in Chrome) instead of inside the plugin.
// It lets you work on the UI without Ableton: the gain slider works, and the meters show fake
// audio that follows the gain.
export function createMockHost() {
  console.info("[ui] Not running inside the plugin - using the mock host (fake data).");

  const RANGES = { gain: { min: -60, max: 12, initial: 0 } };
  const parameters = new Map();

  function parameter(name) {
    if (parameters.has(name)) return parameters.get(name);

    const range = RANGES[name] ?? { min: 0, max: 1, initial: 0 };
    let normalised = (range.initial - range.min) / (range.max - range.min);
    const listeners = new Set();

    const p = {
      get range() { return { min: range.min, max: range.max }; },
      get value() { return range.min + normalised * (range.max - range.min); },
      get normalised() { return normalised; },
      setNormalised(v) {
        normalised = v;
        listeners.forEach((fn) => fn());
      },
      beginGesture() {},
      endGesture() {},
      onChange(fn) {
        listeners.add(fn);
        return () => listeners.delete(fn);
      },
    };
    parameters.set(name, p);
    return p;
  }

  // Fake audio: a wobbling input level, and an output that is the input times the gain.
  const levelListeners = new Map();
  setInterval(() => {
    const t = performance.now() / 1000;
    const gain = 10 ** (parameter("gain").value / 20);
    const base = 0.3 + 0.25 * Math.sin(t * 2.1) * Math.sin(t * 0.7);
    const input = { l: Math.abs(base), r: Math.abs(base) * 0.85 };
    const output = { l: input.l * gain, r: input.r * gain };

    const payload = { input, output };
    for (const [source, callbacks] of levelListeners)
      for (const callback of callbacks) callback(payload[source]);
  }, 1000 / 30);

  return {
    parameter,
    onLevels(source, callback) {
      if (!levelListeners.has(source)) levelListeners.set(source, new Set());
      levelListeners.get(source).add(callback);
      return () => levelListeners.get(source).delete(callback);
    },
    forwardKey(keyEvent) {
      console.debug("[mock host] forwardKey", keyEvent);
    },
  };
}
