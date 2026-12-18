// A labelled slider with a numeric readout, bound to one plugin parameter.
//
//   createParameterSlider({ parent, parameter: host.parameter("ratio"), label: "Ratio", unit: ":1" })
import "./parameterSlider.css";
import type { Parameter } from "../bridge/types";

export interface ParameterSliderOptions {
  parent: HTMLElement;
  parameter: Parameter;
  label: string;
  unit: string;
  /** Decimal places in the readout. Default 1. */
  decimals?: number;
}

export function createParameterSlider({
  parent,
  parameter,
  label,
  unit,
  decimals = 1,
}: ParameterSliderOptions) {
  const root = document.createElement("div");
  root.className = "parameter-slider";

  const title = document.createElement("div");
  title.className = "parameter-slider__label";
  title.textContent = label;

  const readout = document.createElement("div");
  readout.className = "parameter-slider__readout";

  const slider = document.createElement("input");
  slider.type = "range";
  slider.min = "0";
  slider.max = "1";
  slider.step = "0.001";
  slider.setAttribute("aria-label", label);

  root.append(title, readout, slider);
  parent.append(root);

  // Host -> UI: the value changed (automation, preset load, etc.)
  function render(): void {
    slider.value = String(parameter.normalised);
    readout.textContent = `${parameter.value.toFixed(decimals)} ${unit}`;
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
