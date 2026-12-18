// Composition root: the one place that decides what the UI is made of and wires it together.
// Everything else is a self-contained piece that receives what it needs from here.
import "./styles/base.css";

import { createHost, isRunningInPlugin } from "./bridge/host";
import { createMockHost } from "./bridge/mockHost";
import type { Host, ParameterName } from "./bridge/types";
import { createKeysToggle } from "./components/keysToggle";
import { createLevelMeter } from "./components/levelMeter";
import { createParameterSlider } from "./components/parameterSlider";
import { createSpectrumView } from "./components/spectrumView";
import { createKeyPassthrough } from "./services/keyPassthrough";

// Inside the plugin we talk to the real C++ side; in a plain browser tab, to a fake one.
const host: Host = isRunningInPlugin() ? createHost() : createMockHost();

const app = document.getElementById("app");
if (!app) throw new Error('index.html is missing <div id="app">');
const page: HTMLElement = app; // non-null from here on, also inside functions

// A titled row of controls.
function section(title: string, parent: HTMLElement = page): HTMLElement {
  const root = document.createElement("section");
  root.className = "section";
  const heading = document.createElement("h2");
  heading.className = "section__title";
  heading.textContent = title;
  const body = document.createElement("div");
  body.className = "section__body";
  root.append(heading, body);
  parent.append(root);
  return body;
}

// What the compressor is doing, band by band.
createSpectrumView({ parent: page, host });

// The controls, in three groups side by side.
// Parameter names match the parameter IDs in createLayout() in PluginProcessor.cpp.
const controls = document.createElement("div");
controls.className = "section-row";
page.append(controls);

const compressor = section("Compressor", controls);
const slider = (
  parent: HTMLElement,
  name: ParameterName,
  label: string,
  unit: string,
  decimals = 1,
) => createParameterSlider({ parent, parameter: host.parameter(name), label, unit, decimals });

slider(compressor, "threshold", "Threshold", "dB");
slider(compressor, "ratio", "Ratio", ": 1");
slider(compressor, "attack", "Attack", "ms", 0);
slider(compressor, "release", "Release", "ms", 0);

const sidechainFilter = section("Sidechain range", controls);
slider(sidechainFilter, "scHighpass", "High-pass", "Hz", 0);
slider(sidechainFilter, "scLowpass", "Low-pass", "Hz", 0);

const output = section("Output", controls);
slider(output, "gain", "Gain", "dB");

// Several instances of the same meter component, each watching a different signal.
// The range is a function because the real range arrives from C++ shortly after startup.
const gain = host.parameter("gain");
const meterRange = () => gain.range;
const meters = section("Levels");
createLevelMeter({
  parent: meters,
  host,
  source: "sidechain",
  label: "Sidechain",
  range: meterRange,
});
createLevelMeter({ parent: meters, host, source: "input", label: "In", range: meterRange });
createLevelMeter({ parent: meters, host, source: "output", label: "Out", range: meterRange });

createKeysToggle({ parent: document.body, keys: createKeyPassthrough({ host }) });
