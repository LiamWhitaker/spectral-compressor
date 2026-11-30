// What a meter *is*, independent of how it's drawn: for each channel, the current level and a
// peak-hold value. Levels jump up instantly and fall at a fixed rate; the hold value sticks for
// a moment, then falls too. Pure logic - time is passed in, so it's easy to test.
import { SILENCE_DB, toDb } from "./decibels.js";

export function createMeterModel({ channels = 2, fallDbPerSec = 48, holdMs = 1000 } = {}) {
  // level and hold are in dB. holdSince is the time (ms) the hold value was last raised.
  const state = Array.from({ length: channels }, () => ({
    level: SILENCE_DB,
    hold: SILENCE_DB,
    holdSince: 0,
  }));
  let lastTime = null;

  return {
    /** Per-channel { level, hold } in dB. Read this when drawing. */
    channels: state,

    /** New measurements: an array of linear peaks, one per channel. */
    push(peaks, now) {
      peaks.forEach((linear, i) => {
        const db = toDb(linear);
        const ch = state[i];
        if (db > ch.level) ch.level = db;
        if (db > ch.hold) {
          ch.hold = db;
          ch.holdSince = now;
        }
      });
    },

    /** Move time forward: apply the falloff. Call once per drawn frame. */
    advance(now) {
      const dt = lastTime === null ? 0 : (now - lastTime) / 1000;
      lastTime = now;
      for (const ch of state) {
        ch.level = Math.max(SILENCE_DB, ch.level - fallDbPerSec * dt);
        if (now - ch.holdSince > holdMs) ch.hold = Math.max(ch.level, ch.hold - fallDbPerSec * dt);
      }
    },
  };
}
