# Architecture

The ERP is a **modular monolith**: one C++ server process, one PostgreSQL database, one web
front end. Modules are separated by folders and interfaces rather than by network calls, so a
booking can touch CRM, inventory, pricing and finance in a single database transaction. Any
module can be split into its own service later because modules only talk through defined
functions and the database tables they own.

```
browser ──HTTPS──> TLS proxy / load balancer ──HTTP──> erp-server (C++20, Drogon)
                                                         │  /api/v1/*   JSON API
                                                         │  /*          web app (static files)
                                                         ▼
                                                    PostgreSQL 16
```

## Server layers

| Layer | Folder | Rule |
| --- | --- | --- |
| Core | `server/src/core` | Pure business rules (permissions, passwords, tokens, validation, config). No Drogon or SQL. Unit tested. |
| HTTP | `server/src/http` | Controllers, authentication, audit trail, error mapping. Each controller owns one area of the API. |
| Entry | `server/src/main.cc` | Wiring: configuration, database pool, error handling, security headers, housekeeping jobs. |

## Request flow

1. A controller method (a C++20 coroutine) receives the request.
2. `requireUser(req)` resolves the bearer token to a `UserContext` (user, department, effective
   permissions). Missing, expired or revoked tokens raise `401`.
3. `ctx->require("permission", minimumScope)` returns the caller's scope or raises `403`.
4. Queries apply the scope in SQL (`own`, `team`, `department`, `all`), so data outside the
   caller's reach is never loaded. Records outside scope answer `404`, not `403`, so their
   existence is not revealed.
5. Writes run in a transaction (`TxGuard`) together with their audit record; the response is sent
   only after the commit is confirmed.
6. Any thrown `ApiError` becomes `{"error":{"code","message"}}` with its status. Database
   constraint errors map to `409` / `422`; anything else is logged and answers `500` without
   internal detail.

## Permissions model

- **Permission**: an action on a module, e.g. `leads.write`, `pricing.cost.read`.
- **Scope**: which records it reaches: 1 own, 2 team (the user and their direct reports),
  3 department, 4 all.
- **Role**: a named set of permission + scope pairs. Users can hold several roles; the widest scope
  wins.
- **Grant rule**: assigning roles requires `users.manage` at `all`, and the assigner must already
  hold every permission in those roles at the same or wider scope.

Roles and their grants are data (`roles`, `role_permissions`), so new roles need no code change.

## Adding a module (pattern for Phase 1 onward)

1. Migration `db/migrations/NNNN_<module>.sql`: tables, indexes, permissions rows, grants for the
   seeded roles.
2. Pure rules in `server/src/core/<module>/` with unit tests.
3. A controller in `server/src/http/<module>_controller.{h,cc}` using `requireUser`, `require`,
   scope-filtered SQL, `TxGuard` and `writeAudit`.
4. End-to-end checks appended to `tools/api_smoke_test.sh`.
5. Screens under `web/src/modules/<module>/`, guarded by the same permission keys.
6. Document the endpoints in `docs/api.md`.

## Web app

React 18 + TypeScript, built with Vite, in `web/`. See [web.md](web.md). It calls only the
`/api/v1` endpoints, keeps no business rules of its own beyond hiding what the user cannot use,
and every permission it checks is checked again by the server.

## Background work

Periodic jobs run on the server's event loop (`runEvery`). Today: hourly removal of sessions that
expired or were revoked more than 7 days ago. Heavier automation (reminders, alerts, imports)
will move to a separate worker process reading a PostgreSQL job table, as described in the design
document.

## Known limits of Phase 0

- The server does not terminate TLS; run it behind a proxy that does.
- Client IPs in the audit trail are the direct peer address. Behind a proxy this is the proxy's
  address until trusted-proxy handling for `X-Forwarded-For` is added.
- Password hashing runs on the request thread (about 20 ms per sign-in). Fine for a small team;
  move it to a worker pool if sign-in volume grows.
- Drogon's pipelined PostgreSQL connection does not expose SQLSTATE codes, so constraint errors
  are recognised by PostgreSQL's message text (`server/src/main.cc`).
- `erp-server` caches the files it serves from `ERP_WEB_ROOT`; restart it after replacing the web
  build (deployments do this anyway by starting a new container).
- Pipeline totals are kept per currency and never converted. Quotes convert supplier cost with
  the rate of the day a line is added; there is no rate history or FX gain/loss report yet.
- A quote's rooms count as sold only once accepted; nothing holds rooms for quotes in progress,
  so acceptance re-checks availability and can refuse when another quote took the rooms first.
