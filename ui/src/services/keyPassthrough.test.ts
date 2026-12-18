import { describe, expect, it, vi } from "vitest";
import type { KeyMessage } from "../bridge/types";
import { createKeyPassthrough, type KeyTarget } from "./keyPassthrough";

type Handler = (e: KeyboardEvent) => void;

// A stand-in for `window` that lets the test "press keys".
function makeFakeWindow() {
  const handlers = new Map<string, Handler>();
  const target: KeyTarget = {
    addEventListener: (type, listener) => void handlers.set(type, listener),
    removeEventListener: (type) => void handlers.delete(type),
  };

  function press(
    type: "keydown" | "keyup",
    keyCode: number,
    from: { matchesTextField: boolean } = { matchesTextField: false },
  ) {
    const preventDefault = vi.fn();
    const event = {
      type,
      keyCode,
      repeat: false,
      altKey: false,
      isComposing: false,
      target: { matches: () => from.matchesTextField },
      preventDefault,
    } as unknown as KeyboardEvent;
    handlers.get(type)?.(event);
    return { preventDefault };
  }

  return { target, press, handlers };
}

describe("key passthrough", () => {
  it("forwards a key to the host and stops the page from handling it", () => {
    const forwardKey = vi.fn<(key: KeyMessage) => void>();
    const win = makeFakeWindow();
    createKeyPassthrough({ host: { forwardKey }, target: win.target });

    const { preventDefault } = win.press("keydown", 32); // Space

    expect(forwardKey).toHaveBeenCalledWith({
      type: "down",
      keyCode: 32,
      repeat: false,
      alt: false,
    });
    expect(preventDefault).toHaveBeenCalled();
  });

  it("forwards key releases too", () => {
    const forwardKey = vi.fn();
    const win = makeFakeWindow();
    createKeyPassthrough({ host: { forwardKey }, target: win.target });

    win.press("keyup", 32);

    expect(forwardKey).toHaveBeenCalledWith(expect.objectContaining({ type: "up", keyCode: 32 }));
  });

  it("does nothing while disabled", () => {
    const forwardKey = vi.fn();
    const win = makeFakeWindow();
    const keys = createKeyPassthrough({ host: { forwardKey }, target: win.target });

    keys.setEnabled(false);
    const { preventDefault } = win.press("keydown", 32);

    expect(forwardKey).not.toHaveBeenCalled();
    expect(preventDefault).not.toHaveBeenCalled();
  });

  it("leaves typing in text fields alone", () => {
    const forwardKey = vi.fn();
    const win = makeFakeWindow();
    createKeyPassthrough({ host: { forwardKey }, target: win.target });

    win.press("keydown", 65, { matchesTextField: true });

    expect(forwardKey).not.toHaveBeenCalled();
  });

  it("notifies listeners when toggled, and stops after unsubscribe", () => {
    const win = makeFakeWindow();
    const keys = createKeyPassthrough({ host: { forwardKey: vi.fn() }, target: win.target });
    const listener = vi.fn();
    const unsubscribe = keys.onChange(listener);

    keys.toggle();
    expect(listener).toHaveBeenLastCalledWith(false);
    expect(keys.enabled).toBe(false);

    unsubscribe();
    keys.toggle();
    expect(listener).toHaveBeenCalledTimes(1);
  });

  it("stops listening after dispose", () => {
    const forwardKey = vi.fn();
    const win = makeFakeWindow();
    const keys = createKeyPassthrough({ host: { forwardKey }, target: win.target });

    keys.dispose();
    win.press("keydown", 32);

    expect(forwardKey).not.toHaveBeenCalled();
  });
});
