import { fileURLToPath } from "node:url";
import { defineConfig } from "vitest/config";

export default defineConfig({
  // Relative URLs, so the built page works from the plugin's embedded-resource origin.
  base: "./",

  resolve: {
    alias: {
      // JUCE's JS bridge, copied into ui/juce/ by CMake. Types: src/bridge/juce.d.ts
      "@juce": fileURLToPath(new URL("./juce/index.js", import.meta.url)),
    },
  },

  server: {
    host: "localhost",
    port: 5173,
    strictPort: true, // the plugin's dev build expects exactly this URL
  },

  build: {
    // Emit exactly three files with fixed names (index.html, app.js, app.css) so the C++ side
    // can embed and serve them without a generated file list.
    assetsDir: "",
    cssCodeSplit: false,
    rollupOptions: {
      output: {
        entryFileNames: "app.js",
        chunkFileNames: "app.js",
        assetFileNames: "app[extname]",
      },
    },
  },

  test: {
    include: ["src/**/*.test.ts"],
    environment: "node", // our tests cover logic, not the DOM
  },
});
