import { defineConfig } from "vitest/config";
import react from "@vitejs/plugin-react";

// In development the API runs separately; /api is proxied so the browser sees one origin,
// exactly as in production where erp-server serves both the app and the API.
export default defineConfig({
  plugins: [react()],
  server: {
    port: 5173,
    proxy: { "/api": process.env.ERP_API_URL ?? "http://localhost:8080" },
  },
  build: { outDir: "dist", sourcemap: true },
  test: { environment: "jsdom", globals: true, include: ["src/**/*.test.{ts,tsx}"] },
});
