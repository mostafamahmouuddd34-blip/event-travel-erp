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
| 400 | `invalid_dates`, `reason_required`, `use_convert`, `lead_disqualified`, `invalid_owner`, `invalid_contact`, `invalid_event`, `too_long` (sales modules) |
| 403 | `forbidden`, `cannot_grant` |
| 404 | `not_found` (also returned for records outside your scope) |
| 409 | `already_exists`, `lead_converted`, `company_exists` |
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

## Sales modules (Phase 2)

Every record has an owner, and the caller's scope for the module decides which records they
reach (own, team, department, all). Lists accept `limit`; text search is `q`. Money is an exact
decimal string (`"48000.00"`) with a three-letter `currency`; totals are kept per currency.
Dates are `YYYY-MM-DD`, timestamps ISO 8601 UTC. An empty string or `null` clears an optional
field on update.

| Method and path | Permission | Notes |
| --- | --- | --- |
| `GET /events` | `events.read` | Filters `status`, `q`, `upcoming=1`. People without `events.write`/`events.approve` see only approved and archived events |
| `POST /events` | `events.write` | `{name, city, country, start_date, end_date, industry?, venue?, organizer?, website?, expected_visitors?, expected_exhibitors?, notes?}`; starts as `draft` |
| `GET /events/{id}`, `PATCH /events/{id}` | `events.read` / `events.write` | End date may not be before start date |
| `POST /events/{id}/status` | `events.approve` for `approved`/`draft`, `events.write` for `archived` | Approving opens the event for sourcing and sales |
| `GET /companies` | `crm.read` | Filters `q` (also searches contacts), `owner=me` |
| `POST /companies`, `PATCH /companies/{id}` | `crm.write` | `{name, industry?, country?, city?, website?, phone?, email?, notes?, owner_id?}`; names are unique ignoring case |
| `GET /companies/{id}` | `crm.read` | Includes `contacts`, and `opportunities` when the caller has `pipeline.read` (within that scope) |
| `POST /companies/{id}/contacts`, `PATCH /contacts/{id}` | `crm.write` | `{full_name, job_title?, email?, phone?, locale?, is_primary?, notes?}`; one primary contact per company |
| `GET /leads` | `leads.read` | Filters `status`, `open=1`, `owner=me|unassigned|<id>`, `event_id`, `q`. Team scope and wider also sees the unassigned pool |
| `POST /leads` | `leads.write` | `{company_name, contact_*?, country?, industry?, website?, event_id?, source?, notes?, owner_id?}`. Owner defaults to you; another owner needs `leads.assign`; `null` (pool) needs `leads.assign` or `leads.write` at `all` |
| `GET /leads/{id}`, `PATCH /leads/{id}` | `leads.read` / `leads.write` | `disqualified` needs `disqualify_reason`; `converted` only via convert; converted leads are closed |
| `POST /leads/{id}/assign` | `leads.assign` | `{owner_id}` or `{owner_id: null}`; the new owner must be within your reach and hold `leads.write` |
| `POST /leads/{id}/convert` | `leads.write` + `crm.write` + `pipeline.write` | Optional `{company_id, title, estimated_value, currency, rooms, nights, expected_close}`. Creates or links the company (by name) and contact and opens a `prospecting` deal, in one transaction. Returns `{lead, company_id, contact_id, opportunity}` |
| `GET /assignees?module=leads|crm|pipeline` | write permission of that module | People you may give records to |
| `GET /opportunities` | `pipeline.read` | Filters `stage`, `open=1`, `owner`, `company_id`, `event_id`, `q` |
| `POST /opportunities`, `PATCH /opportunities/{id}` | `pipeline.write` | `{title, company_id, contact_id?, event_id?, stage?, estimated_value?, currency?, rooms?, nights?, expected_close?, lost_reason?, notes?, owner_id?}`. `lost` needs `lost_reason`; `closed_at` is set on won/lost and cleared on reopening |
| `GET /opportunities/{id}` | `pipeline.read` | |
| `GET /pipeline/summary` | `pipeline.read` | Count and totals per stage and currency (closed deals: last three months), `owner=me` |
| `GET /activities?entity_type=&entity_id=` | read permission of that record | Calls, emails, meetings, notes, tasks on a `lead`, `company` or `opportunity` |
| `GET /activities/tasks` | signed in | Your open follow-up tasks, soonest first |
| `POST /activities` | write permission of that record | `{entity_type, entity_id, kind, subject, body?, due_at?, owner_id?, done?}`; non-task kinds are logged as done |
| `PATCH /activities/{id}` | owner or author, else write permission | `{subject?, body?, due_at?, done?, owner_id?}` |

The dashboard adds `leads`, `pipeline`, `tasks` and `upcoming_events` sections for people with
the matching permissions.

## Seeded roles

`owner`, `department_manager`, `researcher`, `sales_executive`, `sales_manager`,
`sourcing_officer`, `pricing_analyst`, `operations_agent`, `accountant`, `finance_manager`,
`hr_officer`. Permissions for modules that arrive in later phases (events, leads, hotels,
pricing, CRM, pipeline, packages, bookings, finance, HR) are already defined, so access is
settled before those screens exist.
