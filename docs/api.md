# API reference

All endpoints are under `/api/v1`, take and return JSON, and (except `health` and
`auth/login`) need `Authorization: Bearer <token>`.

Errors always look like this; `code` is stable and is what the front end translates:

```json
{ "error": { "code": "forbidden", "message": "Missing permission: users.manage" } }
```

| Status | Typical codes |
| --- | --- |
| 400 | `invalid_json`, `missing_field`, `invalid_field`, `invalid_email`, `password_too_short`, `unknown_role`, `unknown_department` |
| 401 | `unauthenticated`, `invalid_credentials` |
| 403 | `forbidden`, `cannot_grant` |
| 404 | `not_found` (also returned for records outside your scope) |
| 409 | `already_exists` |
| 423 | `account_locked` |

## Permissions and scopes

Each role grants permissions, each with a scope: `own` (records you own), `team` (you and the
people you manage), `department`, or `all`. A user's effective scope for a permission is the
widest one any of their roles grants. `GET /roles` lists the full matrix.

A user with `users.manage` can only assign roles whose permissions they hold themselves at the
same or wider scope (`cannot_grant` otherwise), which prevents privilege escalation.

## Endpoints

| Method and path | Permission | Notes |
| --- | --- | --- |
| `GET /health` | none | `{"status":"ok","database":"ok"}`, 503 when the database is down |
| `POST /auth/login` | none | `{email, password}` → `{token, expires_at, user}` |
| `POST /auth/logout` | signed in | Ends the current session |
| `GET /auth/me` | signed in | Profile and effective permissions with scopes |
| `PATCH /auth/me` | signed in | `{full_name?, locale?}`: own display name and interface language |
| `POST /auth/password` | signed in | `{current_password, new_password}`; signs out your other sessions |
| `GET /dashboard` | signed in | Home screen data. Always: `me`, `access` (modules and widest scope), `my_activity`. Adds `people` with `users.read`, `roles` with `roles.read`, `security` and `recent_activity` with `audit.read`, each filtered by the caller's scope |
| `GET /departments` | signed in | Names in English and Arabic |
| `GET /roles` | `roles.read` | Roles with their permissions and scopes |
| `GET /users` | `users.read` | Filtered by your scope |
| `GET /users/{id}` | `users.read` | 404 when outside your scope |
| `POST /users` | `users.manage` (all) | `{email, full_name, password, department?, manager_id?, locale?, roles?}` |
| `PATCH /users/{id}` | `users.manage` (all) | Any of `full_name, department, manager_id, locale, is_active, password, roles`; deactivating or resetting a password ends that user's sessions |
| `GET /audit` | `audit.read` | Filters `entity_type`, `entity_id`, `limit` (≤ 500), `before_id` for paging |

## Seeded roles

`owner`, `department_manager`, `researcher`, `sales_executive`, `sales_manager`,
`sourcing_officer`, `pricing_analyst`, `operations_agent`, `accountant`, `finance_manager`,
`hr_officer`. Permissions for modules that arrive in later phases (events, leads, hotels,
pricing, CRM, pipeline, packages, bookings, finance, HR) are already defined, so access is
settled before those screens exist.
