// Shared <canvas> helpers for the components that draw.

/**
 * Sizes a canvas for crisp drawing on HiDPI screens and returns its 2D context, scaled so the
 * drawing code can keep working in CSS pixels. (A canvas has its own pixel grid; this makes it
 * match the screen's real resolution.)
 */
export function setUpCanvas(
  canvas: HTMLCanvasElement,
  width: number,
  height: number,
): CanvasRenderingContext2D {
  const dpr = window.devicePixelRatio || 1;
  canvas.width = width * dpr;
  canvas.height = height * dpr;
  canvas.style.width = `${width}px`;
  canvas.style.height = `${height}px`;
  const ctx = canvas.getContext("2d");
  if (!ctx) throw new Error("Canvas 2D context unavailable");
  ctx.scale(dpr, dpr);
  return ctx;
}

/** Reads a CSS custom property (e.g. "--accent") as seen by `element`, with a fallback. */
export function cssVar(element: Element, name: string, fallback: string): string {
  return getComputedStyle(element).getPropertyValue(name).trim() || fallback;
}
