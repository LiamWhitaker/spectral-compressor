// The "host" is everything on the other side of the plugin boundary: the C++ plugin, and
// through it the DAW. This file is the ONLY place that talks to JUCE. The rest of the UI sees
// just the small, domain-shaped interface returned by createHost() - and mockHost.js
// provides the same interface so the UI can run in a plain browser.
//
//   host.parameter(name)            -> a plugin parameter (see below)
//   host.onLevels(source, fn)       -> subscribe to meter peaks; returns an unsubscribe function
//   host.forwardKey(keyEvent)       -> hand a key press back to the DAW
import * as Juce from "../../juce/index.js";

/** True when the page is running inside the plugin (C++ has registered its controls). */
export function isRunningInPlugin() {
  return (window.__JUCE__?.initialisationData?.__juce__sliders?.length ?? 0) > 0;
}

export function createHost() {
  // --- Meters ---------------------------------------------------------------
  // C++ sends one "levels" event ~30x/sec: { input: {l, r}, output: {l, r} } (linear peaks).
  // We fan it out to whoever subscribed to each source.
  const levelListeners = new Map(); // source name -> Set of callbacks
  window.__JUCE__.backend.addEventListener("levels", (payload) => {
    for (const [source, callbacks] of levelListeners) {
      const peaks = payload[source];
      if (peaks) for (const callback of callbacks) callback(peaks);
    }
  });

  function onLevels(source, callback) {
    if (!levelListeners.has(source)) levelListeners.set(source, new Set());
    levelListeners.get(source).add(callback);
    return () => levelListeners.get(source).delete(callback);
  }

  // --- Parameters -----------------------------------------------------------
  // Parameter shape:
  //   range              { min, max } in the parameter's own units (e.g. dB). Note: this is
  //                      only the real range once C++ has sent it, shortly after startup -
  //                      read it when you need it rather than caching it, or listen to onChange.
  //   value              current value in its own units
  //   normalised         current value as 0..1 (what a slider wants)
  //   setNormalised(v)   change it (0..1)
  //   beginGesture() / endGesture()   bracket a drag so the DAW can record automation
  //   onChange(fn)       called when the value or range changes; returns an unsubscribe function
  function parameter(name) {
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
      setNormalised: (v) => state.setNormalisedValue(v),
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
    forwardKey: (keyEvent) => forwardKeyNative(keyEvent),
  };
}
