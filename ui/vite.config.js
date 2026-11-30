import { defineConfig } from "vite";

export default defineConfig({
  // Relative URLs, so the built page works from the plugin's embedded-resource origin.
  base: "./",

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
});
