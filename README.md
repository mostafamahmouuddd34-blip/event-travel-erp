# Event Travel ERP

One platform for a B2B travel agency that sells hotel-backed travel packages to companies
attending international exhibitions and trade shows: event discovery, lead generation, hotel
sourcing, B2B pricing, CRM, sales pipeline, packages, booking operations, finance and staff.

The business design (modules, roles, workflows, dashboards, requirements, build plan) lives in
the project's design document. This repository holds the system itself.

## Status: Phase 4 (bookings)

| Area | State |
| --- | --- |
| C++20 API server on Drogon, PostgreSQL 16 | Done |
| Sign-in with opaque session tokens (only a SHA-256 of each token is stored) | Done |
| Argon2id password hashing, 12-character minimum, lockout after 5 failed attempts | Done |
| Roles and permissions with record scopes (own, team, department, all), 11 seeded roles | Done |
| Staff accounts: create, edit, deactivate, reset password, assign roles | Done |
| Append-only audit trail with before/after values for every change | Done |
| Arabic and English data, per-user locale | Done |
| Web app: sign-in, role-based dashboard, staff, roles matrix, audit log, my account | Done |
| Arabic/English interface with full right-to-left layout, saved per user | Done |
| Docker image, docker compose stack, CI (unit, API and sanitizer runs) | Done |
| Event calendar: research adds events, management opens them for sales | Done |
| Leads: unassigned pool, assignment, qualification, conversion to client and deal | Done |
| Clients (CRM): companies, contacts, activity history | Done |
| Sales pipeline board, deal stages with loss reasons, follow-up tasks, sales dashboard | Done |
| Hotels and room blocks with pickup, release dates and attrition exposure | Done |
| Pricing rules (markup, margin floor, discount limit) and exchange rates | Done |
| Quotes from contracted rooms and services, approvals, versions, printable proposal | Done |
| Bookings opened from accepted quotes: hotel confirmations, rooming lists, CSV for hotels, vouchers | Done |
| Rooming lists pasted from a spreadsheet and seated in rooms automatically | Done |
| Finance: client invoices, payments, supplier payables | Next |
| Spreadsheet import (Excel / Google Sheets) | Next |
| Single sign-on and multi-factor authentication | Planned |

## Layout

```
server/src/core   business rules with no web or database dependency (unit tested)
server/src/http   HTTP API: controllers, authentication, audit trail
server/tests      unit tests (GoogleTest)
web/src           React + TypeScript app (modules/, i18n/, api/, auth/)
web/e2e           browser end-to-end tests (Playwright) against the real server
db/migrations     SQL schema changes, applied in order by tools/migrate.sh
tools/            migrate.sh, api_smoke_test.sh (end-to-end API checks)
docker/           production image
docs/             API reference and architecture notes
```

## Run it with Docker

```sh
cp .env.example .env            # set a strong ERP_DB_PASSWORD
docker compose up --build -d
docker compose run --rm -e ERP_ADMIN_PASSWORD='choose-a-long-password' \
    api create-admin you@youragency.com "Your Name"
curl -s localhost:8080/api/v1/health
```

## Build from source (Ubuntu 24.04)

```sh
sudo apt-get install build-essential cmake libjsoncpp-dev uuid-dev zlib1g-dev libssl-dev \
    libpq-dev libbrotli-dev libargon2-dev libgtest-dev postgresql-client jq
# Drogon v1.9.10 (see .github/workflows/ci.yml for the exact build flags)
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build
```

Run against a database:

```sh
export ERP_DB_HOST=127.0.0.1 ERP_DB_NAME=erp ERP_DB_USER=erp ERP_DB_PASSWORD=...
./tools/migrate.sh
ERP_ADMIN_PASSWORD='choose-a-long-password' ./build/server/erp-server create-admin you@agency.com "You"
./build/server/erp-server
```

Web app (development, with hot reload; the API must be running on :8080):

```sh
cd web && npm ci && npm run dev        # http://localhost:5173, /api proxied to :8080
npm test                               # unit tests (Vitest)
npm run build                          # production build in web/dist
```

In production `erp-server` serves the built app itself: set `ERP_WEB_ROOT` to the `dist` folder
(the Docker image does this). The browser then talks to one origin, so no CORS is needed.

Demo data for a local trial (never on production):

```sh
BASE_URL=http://localhost:8080 OWNER_EMAIL=... OWNER_PASSWORD=... DEMO_PASSWORD=demo-password-123 tools/seed_demo.sh
```

End-to-end checks against a running server:

```sh
BASE_URL=http://localhost:8080 OWNER_EMAIL=you@agency.com OWNER_PASSWORD=... tools/api_smoke_test.sh
cd web && E2E_BASE_URL=http://localhost:8080 E2E_OWNER_EMAIL=... E2E_OWNER_PASSWORD=... npx playwright test
```

## Configuration

| Variable | Default | Meaning |
| --- | --- | --- |
| `ERP_DB_HOST` / `ERP_DB_PORT` | `127.0.0.1` / `5432` | PostgreSQL server |
| `ERP_DB_NAME` / `ERP_DB_USER` / `ERP_DB_PASSWORD` | `erp` / `erp` / empty | Database credentials |
| `ERP_DB_CONNECTIONS` | `8` | Connection pool size |
| `ERP_HTTP_HOST` / `ERP_HTTP_PORT` | `0.0.0.0` / `8080` | Listen address |
| `ERP_THREADS` | `0` (one per core) | Worker threads |
| `ERP_WEB_ROOT` | empty | Folder of the built web app to serve; empty = API only |
| `ERP_SESSION_HOURS` | `12` | Session lifetime |
| `ERP_MAX_FAILED_LOGINS` / `ERP_LOCKOUT_MINUTES` | `5` / `15` | Lockout policy |

Run the server behind a TLS-terminating proxy or load balancer; it does not serve HTTPS itself.

Further reading: [API reference](docs/api.md) · [Architecture](docs/architecture.md) · [Database](docs/database.md) · [Web app](docs/web.md)
