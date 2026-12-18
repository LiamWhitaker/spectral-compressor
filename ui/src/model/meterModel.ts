// What a meter *is*, independent of how it's drawn: for each channel, the current level and a
// peak-hold value. Levels jump up instantly and fall at a fixed rate; the hold value sticks for
// a moment, then falls too. Pure logic - time is passed in, so it's easy to test.
import { SILENCE_DB, toDb } from "./decibels";

export interface ChannelState {
  /** Current level in dB. */
  level: number;
  /** Peak-hold value in dB. */
  hold: number;
  /** Time (ms) the hold value was last raised. */
  holdSince: number;
}

export interface MeterModelOptions {
  channels?: number;
  fallDbPerSec?: number;
  holdMs?: number;
}

export interface MeterModel {
  /** Per-channel state. Read this when drawing. */
  readonly channels: readonly ChannelState[];
  /** New measurements: linear peaks, one per channel. */
  push(peaks: readonly number[], now: number): void;
  /** Move time forward and apply the falloff. Call once per drawn frame. */
  advance(now: number): void;
}

export function createMeterModel({
  channels = 2,
  fallDbPerSec = 48,
  holdMs = 1000,
}: MeterModelOptions = {}): MeterModel {
  const state: ChannelState[] = Array.from({ length: channels }, () => ({
    level: SILENCE_DB,
    hold: SILENCE_DB,
    holdSince: 0,
  }));
  let lastTime: number | null = null;

  return {
    channels: state,

    push(peaks, now) {
      peaks.forEach((linear, i) => {
        const channel = state[i];
        if (!channel) return;
        const db = toDb(linear);
        if (db > channel.level) channel.level = db;
        if (db > channel.hold) {
          channel.hold = db;
          channel.holdSince = now;
        }
      });
    },

    advance(now) {
      const dt = lastTime === null ? 0 : (now - lastTime) / 1000;
      lastTime = now;
      for (const channel of state) {
        channel.level = Math.max(SILENCE_DB, channel.level - fallDbPerSec * dt);
        if (now - channel.holdSince > holdMs)
          channel.hold = Math.max(channel.level, channel.hold - fallDbPerSec * dt);
      }
    },
  };
}
