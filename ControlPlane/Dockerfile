# syntax=docker/dockerfile:1

# Shadow Gods Control Plane - Node/TypeScript backend + Vite/React admin UI.
#
# Multi-stage build. The two build stages use the full "bookworm" Debian image
# (not slim) because `better-sqlite3` is a native addon that may need to
# compile from source (node-gyp needs python3/make/g++); the final runtime
# stage uses "bookworm-slim" instead - same glibc/Debian release as the
# build stages, so the compiled native binary in node_modules stays valid,
# but without the compiler toolchain, keeping the shipped image small.

# --- Stage 1: backend deps + TypeScript build ---
FROM node:20-bookworm AS backend-build
WORKDIR /app
COPY package.json package-lock.json ./
RUN npm ci
COPY tsconfig.json ./
COPY src ./src
RUN npm run build

# --- Stage 2: backend production dependencies only (no devDependencies) ---
FROM node:20-bookworm AS backend-prod-deps
WORKDIR /app
COPY package.json package-lock.json ./
RUN npm ci --omit=dev

# --- Stage 3: admin web UI build ---
FROM node:20-bookworm AS web-build
WORKDIR /app/web
COPY web/package.json web/package-lock.json ./
RUN npm ci
COPY web/tsconfig.json web/tsconfig.node.json* web/vite.config.ts web/index.html ./
COPY web/src ./src
RUN npm run build

# --- Stage 4: runtime ---
FROM node:20-bookworm-slim AS runtime
ENV NODE_ENV=production
WORKDIR /app

COPY --from=backend-prod-deps /app/node_modules ./node_modules
COPY --from=backend-build /app/dist ./dist
COPY --from=web-build /app/web/dist ./web/dist
COPY package.json ./

# Run as the "node" user the official image already ships (uid/gid 1000,
# the same as the default first Linux user on most dev machines) rather than
# a freshly-allocated system user - that way a bind-mounted ./data host
# directory owned by a typical dev user is writable without extra chown/chmod
# steps on the host. config.ts resolves DB_PATH relative to process.cwd()
# (./data/... by default) and creates the directory itself on boot.
RUN mkdir -p /app/data && chown -R node:node /app
USER node

EXPOSE 8787

HEALTHCHECK --interval=30s --timeout=5s --start-period=10s --retries=3 \
  CMD node -e "fetch('http://127.0.0.1:'+(process.env.PORT||8787)+'/api/health').then(r=>process.exit(r.ok?0:1)).catch(()=>process.exit(1))"

CMD ["node", "dist/index.js"]
