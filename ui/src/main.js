// Composition root: the one place that decides what the UI is made of and wires it together.
// Everything else is a self-contained piece that receives what it needs from here.
import "./styles/base.css";

import { createHost, isRunningInPlugin } from "./bridge/host.js";
import { createMockHost } from "./bridge/mockHost.js";
import { createGainControl } from "./components/gainControl.js";
import { createKeysToggle } from "./components/keysToggle.js";
import { createLevelMeter } from "./components/levelMeter.js";
import { createKeyPassthrough } from "./services/keyPassthrough.js";

// Inside the plugin we talk to the real C++ side; in a plain browser tab, to a fake one.
const host = isRunningInPlugin() ? createHost() : createMockHost();

const app = document.getElementById("app");

const gain = host.parameter("gain"); // matches WebSliderRelay { "gain" } in PluginEditor.h
createGainControl({ parent: app, parameter: gain, label: "Gain", unit: "dB" });

// Two instances of the same meter component, each watching a different signal.
// The range is a function because the real range arrives from C++ shortly after startup.
const meterRange = () => gain.range;
createLevelMeter({ parent: app, host, source: "input", label: "In", range: meterRange });
createLevelMeter({ parent: app, host, source: "output", label: "Out", range: meterRange });

createKeysToggle({ parent: document.body, keys: createKeyPassthrough({ host }) });
