// A labelled slider with a numeric readout, bound to one plugin parameter.
//
//   createGainControl({ parent, parameter: host.parameter("gain"), label: "Gain", unit: "dB" })
import "./gainControl.css";

export function createGainControl({ parent, parameter, label, unit }) {
  const root = document.createElement("div");
  root.className = "gain-control";

  const title = document.createElement("h1");
  title.className = "gain-control__label";
  title.textContent = label;

  const readout = document.createElement("div");
  readout.className = "gain-control__readout";

  const slider = document.createElement("input");
  slider.type = "range";
  slider.min = "0";
  slider.max = "1";
  slider.step = "0.001";

  root.append(title, readout, slider);
  parent.append(root);

  // Host -> UI: the value changed (automation, preset load, etc.)
  function render() {
    slider.value = parameter.normalised;
    readout.textContent = parameter.value.toFixed(1) + " " + unit;
  }
  const unsubscribe = parameter.onChange(render);

  // UI -> host. Drag start/end lets the DAW record automation gestures.
  slider.addEventListener("pointerdown", () => parameter.beginGesture());
  slider.addEventListener("pointerup", () => parameter.endGesture());
  slider.addEventListener("input", () => parameter.setNormalised(parseFloat(slider.value)));

  render();

  return {
    element: root,
    dispose() {
      unsubscribe();
      root.remove();
    },
  };
}
