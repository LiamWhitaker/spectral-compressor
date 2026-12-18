// Keyboard passthrough: the plugin's web view keeps keyboard focus, so the DAW never sees keys
// pressed while it's focused. When this is enabled we swallow each key press here and hand it
// to the host (host.forwardKey -> forwardKeyToHost in PluginEditor.cpp), which re-posts it to
// the DAW's window.
//
// This is behavior only - no UI. See components/keysToggle.ts for the on/off button.
import type { Host, Unsubscribe } from "../bridge/types";

const STORAGE_KEY = "passKeys";
// Keep normal typing working if the UI ever gets text fields.
const TEXT_FIELDS = "input:not([type=range]), textarea, [contenteditable]";

/** The part of `window` we use. Lets tests pass a fake. */
export interface KeyTarget {
  addEventListener(
    type: "keydown" | "keyup",
    listener: (e: KeyboardEvent) => void,
    capture: boolean,
  ): void;
  removeEventListener(
    type: "keydown" | "keyup",
    listener: (e: KeyboardEvent) => void,
    capture: boolean,
  ): void;
}

export interface KeyPassthrough {
  readonly enabled: boolean;
  setEnabled(value: boolean): void;
  toggle(): void;
  onChange(callback: (enabled: boolean) => void): Unsubscribe;
  dispose(): void;
}

export function createKeyPassthrough({
  host,
  target = window,
}: {
  host: Pick<Host, "forwardKey">;
  target?: KeyTarget;
}): KeyPassthrough {
  let enabled = true; // default: on
  try {
    enabled = localStorage.getItem(STORAGE_KEY) !== "0";
  } catch {
    // storage unavailable (private window, tests, ...): just use the default
  }

  const listeners = new Set<(enabled: boolean) => void>();

  function relay(e: KeyboardEvent): void {
    if (!enabled || e.isComposing) return;
    if ((e.target as Element | null)?.matches?.(TEXT_FIELDS)) return;
    e.preventDefault();
    host.forwardKey({
      type: e.type === "keydown" ? "down" : "up",
      keyCode: e.keyCode, // matches Windows virtual-key codes (Space = 32, etc.)
      repeat: e.repeat,
      alt: e.altKey,
    });
  }
  // Capture phase so we see the key before any element handles it.
  target.addEventListener("keydown", relay, true);
  target.addEventListener("keyup", relay, true);

  function setEnabled(value: boolean): void {
    enabled = value;
    try {
      localStorage.setItem(STORAGE_KEY, enabled ? "1" : "0");
    } catch {
      // see above
    }
    for (const fn of listeners) fn(enabled);
  }

  return {
    get enabled() {
      return enabled;
    },
    setEnabled,
    toggle: () => setEnabled(!enabled),
    onChange(callback) {
      listeners.add(callback);
      return () => void listeners.delete(callback);
    },
    dispose() {
      target.removeEventListener("keydown", relay, true);
      target.removeEventListener("keyup", relay, true);
    },
  };
}
