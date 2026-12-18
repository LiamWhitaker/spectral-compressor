// The "Keys to host: ON/OFF" button, bound to a key passthrough service.
//
//   createKeysToggle({ parent: document.body, keys: createKeyPassthrough({ host }) })
import "./keysToggle.css";
import type { KeyPassthrough } from "../services/keyPassthrough";

export interface KeysToggleOptions {
  parent: HTMLElement;
  keys: KeyPassthrough;
}

export function createKeysToggle({ parent, keys }: KeysToggleOptions) {
  const button = document.createElement("button");
  button.type = "button";
  button.className = "keys-toggle";
  button.title = "Send keyboard shortcuts (e.g. Space) through to the host";
  parent.append(button);

  function render(): void {
    button.textContent = "Keys to host: " + (keys.enabled ? "ON" : "OFF");
    button.classList.toggle("keys-toggle--on", keys.enabled);
  }
  const unsubscribe = keys.onChange(render);

  button.addEventListener("click", () => {
    keys.toggle();
    button.blur(); // so Space doesn't re-press the button
  });

  render();

  return {
    element: button,
    dispose() {
      unsubscribe();
      button.remove();
    },
  };
}
