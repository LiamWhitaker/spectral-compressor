// Type declarations for JUCE's JS bridge (ui/juce/index.js, copied from the JUCE sources by
// CMake). JUCE doesn't ship types, so this describes only the parts we use. The "@juce" alias
// to the real file is set up in vite.config.js.

declare module "@juce" {
  interface ListenerList {
    addListener(callback: () => void): number;
    removeListener(id: number): void;
  }

  export interface SliderState {
    readonly properties: {
      start: number;
      end: number;
      skew: number;
      name: string;
      label: string;
      numSteps: number;
      interval: number;
      parameterIndex: number;
    };
    readonly valueChangedEvent: ListenerList;
    readonly propertiesChangedEvent: ListenerList;
    getScaledValue(): number;
    getNormalisedValue(): number;
    setNormalisedValue(value: number): void;
    sliderDragStarted(): void;
    sliderDragEnded(): void;
  }

  export function getSliderState(name: string): SliderState;
  export function getNativeFunction(name: string): (...args: unknown[]) => Promise<unknown>;
}

// The object JUCE injects into the page (or a placeholder, outside the plugin).
interface Window {
  __JUCE__?: {
    initialisationData?: { __juce__sliders?: string[] };
    backend: {
      addEventListener(eventId: string, callback: (payload: unknown) => void): unknown;
    };
  };
}
