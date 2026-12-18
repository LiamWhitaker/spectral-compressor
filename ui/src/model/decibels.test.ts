import { describe, expect, it } from "vitest";
import { dbToFraction, SILENCE_DB, toDb } from "./decibels";

describe("toDb", () => {
  it("converts full scale to 0 dB", () => {
    expect(toDb(1)).toBeCloseTo(0);
  });

  it("converts half amplitude to about -6 dB", () => {
    expect(toDb(0.5)).toBeCloseTo(-6.02, 2);
  });

  it("converts amplitudes above 1 to positive dB", () => {
    expect(toDb(2)).toBeCloseTo(6.02, 2);
  });

  it("floors silence instead of returning -Infinity", () => {
    expect(toDb(0)).toBe(SILENCE_DB);
  });
});

describe("dbToFraction", () => {
  it("places 0 dB at the right spot in -60..12", () => {
    expect(dbToFraction(0, -60, 12)).toBeCloseTo(60 / 72);
  });

  it("maps the range ends to 0 and 1", () => {
    expect(dbToFraction(-60, -60, 12)).toBe(0);
    expect(dbToFraction(12, -60, 12)).toBe(1);
  });

  it("clamps values outside the range", () => {
    expect(dbToFraction(-100, -60, 12)).toBe(0);
    expect(dbToFraction(50, -60, 12)).toBe(1);
  });
});
