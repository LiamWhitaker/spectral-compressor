import { describe, expect, it } from "vitest";
import { bandEdges, hzToFraction, MAX_HZ, MIN_HZ } from "./spectrumScale";

describe("hzToFraction", () => {
  it("maps the ends of the range to 0 and 1", () => {
    expect(hzToFraction(MIN_HZ)).toBeCloseTo(0);
    expect(hzToFraction(MAX_HZ)).toBeCloseTo(1);
  });

  it("is logarithmic: the geometric mean lands in the middle", () => {
    expect(hzToFraction(Math.sqrt(MIN_HZ * MAX_HZ))).toBeCloseTo(0.5);
    // Every octave takes the same width.
    const octave = hzToFraction(200) - hzToFraction(100);
    expect(hzToFraction(4000) - hzToFraction(2000)).toBeCloseTo(octave);
  });

  it("clamps outside the range", () => {
    expect(hzToFraction(5)).toBe(0);
    expect(hzToFraction(0)).toBe(0);
    expect(hzToFraction(40000)).toBe(1);
  });
});

describe("bandEdges", () => {
  it("gives one more edge than there are bands, ascending", () => {
    const edges = bandEdges([100, 200, 400, 800]);
    expect(edges).toHaveLength(5);
    for (let i = 1; i < edges.length; i++) expect(edges[i]).toBeGreaterThan(edges[i - 1] ?? 0);
  });

  it("puts inner edges at the geometric midpoint, so log-spaced bars are equally wide", () => {
    const edges = bandEdges([100, 200, 400]);
    expect(edges[1]).toBeCloseTo(Math.sqrt(100 * 200));
    expect(edges[2]).toBeCloseTo(Math.sqrt(200 * 400));
    const widths = edges.slice(1).map((edge, i) => Math.log2(edge / (edges[i] ?? 1)));
    for (const width of widths) expect(width).toBeCloseTo(1);
  });

  it("each band's centre lies inside its bar", () => {
    const centres = [60, 90, 120, 170, 240, 340];
    const edges = bandEdges(centres);
    centres.forEach((centre, i) => {
      expect(centre).toBeGreaterThan(edges[i] ?? Infinity);
      expect(centre).toBeLessThan(edges[i + 1] ?? -Infinity);
    });
  });

  it("handles no bands and one band", () => {
    expect(bandEdges([])).toEqual([]);
    const [low, high] = bandEdges([1000]);
    expect(low).toBeLessThan(1000);
    expect(high).toBeGreaterThan(1000);
  });
});
