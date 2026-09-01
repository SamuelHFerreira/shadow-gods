import { defineConfig } from "vite";
import react from "@vitejs/plugin-react";

// In production this app is served as static files by the Control Plane's
// own Fastify instance (same origin as /api/*, see ../src/server.ts), so no
// CORS setup is needed there. In local dev, Vite runs on its own port and
// proxies /api to the backend instead - simpler and safer than enabling
// cross-origin cookies for local development.
export default defineConfig({
  plugins: [react()],
  server: {
    port: 5173,
    proxy: {
      "/api": {
        target: "http://localhost:8787",
        changeOrigin: true,
      },
    },
  },
  build: {
    outDir: "dist",
  },
});
