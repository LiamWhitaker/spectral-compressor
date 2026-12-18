// Pure maths for drawing the spectrum on a log-frequency axis. No DOM.

export const MIN_HZ = 20;
export const MAX_HZ = 20000;

/** Where `hz` sits on a log-frequency axis from minHz to maxHz, as a 0..1 fraction (clamped). */
export function hzToFraction(hz: number, minHz = MIN_HZ, maxHz = MAX_HZ): number {
  const f = Math.log(Math.max(hz, 1e-9) / minHz) / Math.log(maxHz / minHz);
  return Math.min(1, Math.max(0, f));
}

/**
 * The edges of the bars for bands with these centre frequencies (ascending): n + 1 edges for n
 * bands. Each inner edge is the geometric midpoint of two neighbouring centres, so on a log axis
 * the bars meet exactly, with no gaps or overlaps. The outer edges mirror the nearest inner one.
 */
export function bandEdges(centres: readonly number[]): number[] {
  const n = centres.length;
  if (n === 0) return [];
  const first = centres[0] ?? 0;
  if (n === 1) return [first / 2 ** (1 / 12), first * 2 ** (1 / 12)];

  const edges: number[] = [];
  for (let i = 0; i < n - 1; i++) edges.push(Math.sqrt((centres[i] ?? 0) * (centres[i + 1] ?? 0)));

  const firstInner = edges[0] ?? first;
  const lastInner = edges[edges.length - 1] ?? first;
  const last = centres[n - 1] ?? first;
  return [(first * first) / firstInner, ...edges, (last * last) / lastInner];
}
