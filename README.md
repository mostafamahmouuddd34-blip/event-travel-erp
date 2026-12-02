# Event Travel ERP

One platform for a B2B travel agency that sells hotel-backed travel packages to companies
attending international exhibitions and trade shows: event discovery, lead generation, hotel
sourcing, B2B pricing, CRM, sales pipeline, packages, booking operations, finance and staff.

The business design (modules, roles, workflows, dashboards, requirements, build plan) lives in
the project's design document. This repository holds the system itself.

## Status: Phase 0 (foundation)

| Area | State |
| --- | --- |
| C++20 API server on Drogon, PostgreSQL 16 | Done |
| Sign-in with opaque session tokens (only a SHA-256 of each token is stored) | Done |
| Argon2id password hashing, 12-character minimum, lockout after 5 failed attempts | Done |
| Roles and permissions with record scopes (own, team, department, all), 11 seeded roles | Done |
| Staff accounts: create, edit, deactivate, reset password, assign roles | Done |
| Append-only audit trail with before/after values for every change | Done |
| Arabic and English data, per-user locale | Done (front end comes next) |
| Docker image, docker compose stack, CI (unit, API and sanitizer runs) | Done |
| Web front end (React, Arabic/English, right-to-left) | Next |
| Spreadsheet import (Excel / Google Sheets) | Next |
| Single sign-on and multi-factor authentication | Planned |

## Layout

```
server/src/core   business rules with no web or database dependency (unit tested)
server/src/http   HTTP API: controllers, authentication, audit trail
server/tests      unit tests (GoogleTest)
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

End-to-end checks against a running server:

```sh
BASE_URL=http://localhost:8080 OWNER_EMAIL=you@agency.com OWNER_PASSWORD=... tools/api_smoke_test.sh
```

## Configuration

| Variable | Default | Meaning |
| --- | --- | --- |
| `ERP_DB_HOST` / `ERP_DB_PORT` | `127.0.0.1` / `5432` | PostgreSQL server |
| `ERP_DB_NAME` / `ERP_DB_USER` / `ERP_DB_PASSWORD` | `erp` / `erp` / empty | Database credentials |
| `ERP_DB_CONNECTIONS` | `8` | Connection pool size |
| `ERP_HTTP_HOST` / `ERP_HTTP_PORT` | `0.0.0.0` / `8080` | Listen address |
| `ERP_THREADS` | `0` (one per core) | Worker threads |
| `ERP_SESSION_HOURS` | `12` | Session lifetime |
| `ERP_MAX_FAILED_LOGINS` / `ERP_LOCKOUT_MINUTES` | `5` / `15` | Lockout policy |

Run the server behind a TLS-terminating proxy or load balancer; it does not serve HTTPS itself.

Further reading: [API reference](docs/api.md) · [Architecture](docs/architecture.md) · [Database](docs/database.md)
