// The contract between the UI and the plugin. Both the real host (host.ts) and the fake one
// (mockHost.ts) must implement `Host`, so TypeScript flags any mismatch. When you add a
// parameter or a meter in C++, add it here first and the compiler shows everything that needs
// updating.

export type Unsubscribe = () => void;

/**
 * IDs of the parameters the plugin exposes. Must match the parameter IDs in createLayout() in
 * PluginProcessor.cpp (the editor creates one relay per parameter, named by its ID).
 */
export type ParameterName =
  "threshold" | "ratio" | "attack" | "release" | "scHighpass" | "scLowpass" | "gain";

/** Metering points the plugin publishes. Must match the keys sent by timerCallback in PluginEditor.cpp. */
export type MeterSource = "input" | "output" | "sidechain";

export interface Range {
  min: number;
  max: number;
}

export interface Parameter {
  /**
   * The parameter's range in its own units (e.g. dB). This is only the real range once C++ has
   * sent it, shortly after startup - read it when you need it rather than caching it, or
   * listen with onChange.
   */
  readonly range: Range;
  /** Current value in its own units. */
  readonly value: number;
  /** Current value as 0..1 (what a slider wants). */
  readonly normalised: number;
  setNormalised(value: number): void;
  /** Bracket a drag with these so the DAW can record it as one automation gesture. */
  beginGesture(): void;
  endGesture(): void;
  /** Called when the value or the range changes. */
  onChange(callback: () => void): Unsubscribe;
}

/** Linear peak levels (0..1+) for the left and right channels. */
export interface StereoPeaks {
  l: number;
  r: number;
}

/** The "levels" event C++ sends ~30 times a second. */
export type LevelsPayload = Record<MeterSource, StereoPeaks>;

/** A key press to hand back to the DAW. keyCode matches Windows virtual-key codes (Space = 32). */
export interface KeyMessage {
  type: "down" | "up";
  keyCode: number;
  repeat: boolean;
  alt: boolean;
}

/** Everything on the other side of the plugin boundary: the C++ plugin, and through it the DAW. */
export interface Host {
  parameter(name: ParameterName): Parameter;
  onLevels(source: MeterSource, callback: (peaks: StereoPeaks) => void): Unsubscribe;
  forwardKey(key: KeyMessage): void;
}
