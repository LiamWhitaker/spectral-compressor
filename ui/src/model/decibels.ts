// Pure decibel helpers. No DOM, no JUCE.

/** Anything quieter than this is treated as silence. */
export const SILENCE_DB = -120;

/** Linear amplitude (0..1+) to decibels, floored at SILENCE_DB. */
export function toDb(linear: number): number {
  return Math.max(SILENCE_DB, 20 * Math.log10(Math.max(linear, 1e-6)));
}

/** Where `db` sits between min and max, as a 0..1 fraction (clamped). */
export function dbToFraction(db: number, min: number, max: number): number {
  const clamped = Math.min(max, Math.max(min, db));
  return (clamped - min) / (max - min);
}
