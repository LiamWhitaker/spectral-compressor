// The real host: talks to the C++ plugin through JUCE's JS bridge. This file is the ONLY place
// that imports JUCE. The rest of the UI sees just the `Host` interface from types.ts, which
// mockHost.ts also implements so the UI can run in a plain browser.
import * as Juce from "@juce";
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

/** True when the page is running inside the plugin (C++ has registered its controls). */
export function isRunningInPlugin(): boolean {
  return (window.__JUCE__?.initialisationData?.__juce__sliders?.length ?? 0) > 0;
}

export function createHost(): Host {
  const backend = window.__JUCE__?.backend;
  if (!backend) throw new Error("createHost() called outside the plugin (no window.__JUCE__)");

  // --- Meters ---------------------------------------------------------------
  // C++ sends one "levels" event ~30x/sec: { input, output, sidechain }, each {l, r} (linear
  // peaks).
  // We fan it out to whoever subscribed to each source.
  const levelListeners = new Map<MeterSource, Set<(peaks: StereoPeaks) => void>>();

  backend.addEventListener("levels", (payload) => {
    const levels = payload as LevelsPayload;
    for (const [source, callbacks] of levelListeners) {
      const peaks = levels[source];
      if (peaks) for (const callback of callbacks) callback(peaks);
    }
  });

  function onLevels(source: MeterSource, callback: (peaks: StereoPeaks) => void): Unsubscribe {
    const callbacks = levelListeners.get(source) ?? new Set();
    levelListeners.set(source, callbacks);
    callbacks.add(callback);
    return () => void callbacks.delete(callback);
  }

  // --- Spectrum -------------------------------------------------------------
  // C++ sends one "spectrum" event ~30x/sec with per-band levels (see SpectrumPayload).
  const spectrumListeners = new Set<(spectrum: SpectrumPayload) => void>();
  backend.addEventListener("spectrum", (payload) => {
    for (const callback of spectrumListeners) callback(payload as SpectrumPayload);
  });

  function onSpectrum(callback: (spectrum: SpectrumPayload) => void): Unsubscribe {
    spectrumListeners.add(callback);
    return () => void spectrumListeners.delete(callback);
  }

  // --- Parameters -----------------------------------------------------------
  function parameter(name: ParameterName): Parameter {
    const state = Juce.getSliderState(name);
    return {
      get range() {
        return { min: state.properties.start, max: state.properties.end };
      },
      get value() {
        return state.getScaledValue();
      },
      get normalised() {
        return state.getNormalisedValue();
      },
      setNormalised: (value) => state.setNormalisedValue(value),
      beginGesture: () => state.sliderDragStarted(),
      endGesture: () => state.sliderDragEnded(),
      onChange(callback) {
        const a = state.valueChangedEvent.addListener(callback);
        const b = state.propertiesChangedEvent.addListener(callback);
        return () => {
          state.valueChangedEvent.removeListener(a);
          state.propertiesChangedEvent.removeListener(b);
        };
      },
    };
  }

  // --- Keyboard -------------------------------------------------------------
  // Implemented in C++ (forwardKeyToHost in PluginEditor.cpp).
  const forwardKeyNative = Juce.getNativeFunction("forwardKey");

  return {
    parameter,
    onLevels,
    onSpectrum,
    forwardKey: (key) => void forwardKeyNative(key),
  };
}
