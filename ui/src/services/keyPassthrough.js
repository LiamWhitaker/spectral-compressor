// Keyboard passthrough: the plugin's web view keeps keyboard focus, so the DAW never sees keys
// pressed while it's focused. When this is enabled we swallow each key press here and hand it
// to the host (host.forwardKey -> forwardKeyToHost in PluginEditor.cpp), which re-posts it to
// the DAW's window.
//
// This is behavior only - no UI. See components/keysToggle.js for the on/off button.
const STORAGE_KEY = "passKeys";
// Keep normal typing working if the UI ever gets text fields.
const TEXT_FIELDS = "input:not([type=range]), textarea, [contenteditable]";

export function createKeyPassthrough({ host, target = window }) {
  let enabled = true; // default: on
  try {
    enabled = localStorage.getItem(STORAGE_KEY) !== "0";
  } catch {}

  const listeners = new Set();

  function relay(e) {
    if (!enabled || e.isComposing) return;
    if (e.target.matches?.(TEXT_FIELDS)) return;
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

  function setEnabled(value) {
    enabled = value;
    try {
      localStorage.setItem(STORAGE_KEY, enabled ? "1" : "0");
    } catch {}
    listeners.forEach((fn) => fn(enabled));
  }

  return {
    get enabled() {
      return enabled;
    },
    setEnabled,
    toggle: () => setEnabled(!enabled),
    onChange(fn) {
      listeners.add(fn);
      return () => listeners.delete(fn);
    },
    dispose() {
      target.removeEventListener("keydown", relay, true);
      target.removeEventListener("keyup", relay, true);
    },
  };
}
