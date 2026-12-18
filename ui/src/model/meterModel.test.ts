import { describe, expect, it } from "vitest";
import { SILENCE_DB } from "./decibels";
import { createMeterModel } from "./meterModel";

// 48 dB/s fall, 1 s hold - the defaults.
function makeModel() {
  const model = createMeterModel({ channels: 2, fallDbPerSec: 48, holdMs: 1000 });
  model.advance(0); // start the clock
  return model;
}

describe("meter model", () => {
  it("starts silent", () => {
    const model = makeModel();
    expect(model.channels[0]?.level).toBe(SILENCE_DB);
    expect(model.channels[0]?.hold).toBe(SILENCE_DB);
  });

  it("rises instantly to a new peak, per channel", () => {
    const model = makeModel();
    model.push([1, 0.5], 0);
    expect(model.channels[0]?.level).toBeCloseTo(0);
    expect(model.channels[1]?.level).toBeCloseTo(-6.02, 2);
  });

  it("falls at the configured rate", () => {
    const model = makeModel();
    model.push([1, 1], 0);
    model.advance(500);
    expect(model.channels[0]?.level).toBeCloseTo(-24); // 0.5 s * 48 dB/s
  });

  it("never falls below silence", () => {
    const model = makeModel();
    model.push([1, 1], 0);
    model.advance(10_000);
    expect(model.channels[0]?.level).toBe(SILENCE_DB);
  });

  it("keeps the peak-hold value until the hold time has passed", () => {
    const model = makeModel();
    model.push([1, 1], 0);
    model.advance(900);
    expect(model.channels[0]?.hold).toBeCloseTo(0);
  });

  it("lets the hold value fall after the hold time, but not below the level", () => {
    const model = makeModel();
    model.push([1, 1], 0);
    model.advance(1500);
    const channel = model.channels[0]!;
    expect(channel.hold).toBeLessThan(0);
    expect(channel.hold).toBeGreaterThanOrEqual(channel.level);
  });

  it("ignores a quieter peak while the level is still higher", () => {
    const model = makeModel();
    model.push([1, 1], 0);
    model.push([0.1, 0.1], 10);
    expect(model.channels[0]?.level).toBeCloseTo(0);
  });

  it("ignores extra values beyond the channel count", () => {
    const model = makeModel();
    expect(() => model.push([1, 1, 1], 0)).not.toThrow();
  });
});
