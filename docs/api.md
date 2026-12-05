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

## Hotels, pricing and quotes (Phase 3)

Supplier cost (a block's `net_rate` and `exposure`, a quote's `cost_total`, `margin`,
`margin_pct` and its lines' `unit_cost`) is returned only to callers with `pricing.cost.read`.
Everyone else gets the sell side and a `margin_band` (`healthy`, `low` within 5 points of the
floor, `below_floor`, or `none`). Percentages are decimal strings (`"12.50"`).

| Method and path | Permission | Notes |
| --- | --- | --- |
| `GET /hotels` | `hotels.read` | Filters `q`, `country`, `active=1` |
| `POST /hotels`, `PATCH /hotels/{id}` | `hotels.write` | `{name, city, country, address?, stars? (1-5), website?, phone?, email?, contact_name?, notes?, active?}`; unique per name and city |
| `GET /hotels/{id}` | `hotels.read` | Includes `blocks` |
| `GET /room-blocks` | `hotels.read` | Filters `event_id`, `hotel_id`, `status`, `upcoming=1`, `available=1` (not released, rooms left). Each block has `sold` (accepted quotes), `held` (quotes in progress), `available`, `at_risk` (rooms still to sell before the attrition allowance, contracted blocks only), `list_rate` (cost plus the event's markup, block currency), `days_to_release` |
| `POST /room-blocks`, `PATCH /room-blocks/{id}` | `hotels.write` | `{hotel_id, event_id, room_type, rooms, check_in, check_out, net_rate, currency, breakfast?, distance_km?, release_date?, attrition_pct?, cancellation_terms?, status?, notes?}`. Event must be approved, hotel active; check-out after check-in; release on or before check-in. Rooms cannot drop below `sold` (409 `rooms_below_sold`); once quoted, hotel, event, dates and currency are fixed (409 `block_in_use`) |
| `GET /pricing` | `pricing.read` | `{default, events: [...], fx: [...]}` |
| `PUT /pricing/rules` | `pricing.write` | `{event_id?, markup_pct, floor_pct (< 100), discount_limit_pct}`; without `event_id` changes the default |
| `DELETE /pricing/rules/{event_id}` | `pricing.write` | The event falls back to the default |
| `PUT /pricing/fx` | `pricing.write` | `{currency, usd_rate}`: US dollars per unit, up to 8 decimals. USD is fixed at 1 (400 `base_currency`) |
| `GET /quotes` | `packages.read` (scope on the deal owner) | Filters `status`, `opportunity_id`, `q`, `current=1` (hide superseded). Each quote has `label` ("Q-1042 v2") and `can_approve` |
| `POST /quotes` | `packages.write` | `{opportunity_id, currency?, valid_until?, discount_pct?, notes?}`; the deal must be open (409 `deal_closed`) |
| `GET /quotes/{id}`, `PATCH /quotes/{id}` | `packages.read` / `packages.write` | Includes `lines`. Only drafts change (409 `quote_locked`); currency only while there are no lines |
| `POST /quotes/{id}/lines` | `packages.write` | Rooms: `{kind: "room", room_block_id, quantity, nights?, unit_price?}`: block of the deal's event, not released, enough rooms (409 `not_enough_rooms`); cost converted at today's rate (400 `fx_missing`); price defaults to the list price. Services: `{kind: transfer/pass/meeting/other, description, quantity, unit_cost, unit_price}` |
| `PATCH /quotes/{id}/lines/{line}`, `DELETE ...` | `packages.write` | `{quantity?, nights?, unit_price?, unit_cost? (services), description?}` |
| `POST /quotes/{id}/submit` | `packages.write` | Draft with lines. Approved at once when within the rule; otherwise `pending_approval` with `needs_discount_approval` (discount above the limit) and/or `needs_floor_approval` (margin below the floor). The rule in force is kept on the quote |
| `POST /quotes/{id}/approve` | `pricing.discount.approve` / `pricing.floor.approve` reaching the deal owner | Signs off what the caller may; approved when nothing is left. Not on your own quote (403 `self_approval`) |
| `POST /quotes/{id}/reject` | as approve | `{reason}`; back to draft with `review_note` |
| `POST /quotes/{id}/reopen` | `packages.write` | Pending or approved back to draft; approvals are cleared |
| `POST /quotes/{id}/send` | `packages.write` | Approved only; moves a `prospecting` deal to `proposal` |
| `POST /quotes/{id}/accept` | `packages.write` | Sent only. Re-checks rooms, marks the deal won at the quote total and currency, supersedes the deal's other open quotes |
| `POST /quotes/{id}/decline` | `packages.write` | `{reason}` |
| `POST /quotes/{id}/revise` | `packages.write` | Sent or declined: copies into a new draft version (same number, locked costs kept); a sent original becomes `superseded` |

The dashboard adds `inventory` (for `hotels.read`; `exposure_totals` only with cost access) and
`quotes` (counts in scope and `waiting_for_me`).

## Bookings (Phase 4)

Accepting a quote opens a booking that holds its rooms: one `booking_rooms` row per block,
with the rooms quoted. From then on a block's `sold` counts the rooms in bookings that are not
cancelled, so giving rooms back or cancelling frees them for other quotes. Who sees a booking
follows the deal owner's scope, as for quotes, plus the booking's assignee. Each booking has
`label` ("B-2001"), `rooms_total`, `rooms_confirmed`, `rooms_named` (rooms with at least one
guest), `guest_count`, `unassigned_count`, `check_in`, `check_out` and `rooming_due` (the
block's release date, else two weeks before check-in).

| Method and path | Permission | Notes |
| --- | --- | --- |
| `GET /bookings` | `bookings.read` | Filters `status`, `event_id`, `q` (client, deal, booking number or guest name), `assignee=me`, `due=1` (in progress with names due within 14 days or late) |
| `GET /bookings/{id}` | `bookings.read` | Includes `rooms` (with the block and hotel, `confirmation_no`, `occupancy`, `named_rooms`) and `guests` |
| `PATCH /bookings/{id}` | `bookings.write` | `{assignee_id?, notes?}`; the assignee must hold `bookings.write` (see `GET /assignees?module=bookings`) |
| `PATCH /bookings/{id}/rooms/{room}` | `bookings.write` | `{confirmation_no?, rooms?, occupancy? (1-4)}`. More rooms only if the block has them (409 `not_enough_rooms`); fewer not below a room with guests (409 `rooms_in_use`); occupancy not below a room's guests (409 `room_full`) |
| `POST /bookings/{id}/guests` | `bookings.write` | `{full_name, email?, phone?, nationality?, booking_room_id?, room_no?, arrival?, departure?, requests?}`. Without `room_no` the first room with space; the stay must be within the block's dates (400 `invalid_dates`); 409 `room_full` |
| `PATCH /bookings/{id}/guests/{guest}`, `DELETE ...` | `bookings.write` | Same fields; moving to another room set without a number picks the first free room |
| `POST /bookings/{id}/guests/import` | `bookings.write` | `{text}`: pasted rows, tab- or comma-separated: name, email, phone, nationality. A header row is skipped; up to 1,000 lines; any bad line rejects the paste (400 `invalid_row`, "Line N: ...") |
| `POST /bookings/{id}/assign` | `bookings.write` | Seats every guest without a room, in the order they were added, filling each room to its occupancy |
| `POST /bookings/{id}/confirm` | `bookings.write` | Every room held needs the hotel's confirmation (409 `rooms_unconfirmed`) and a guest (409 `names_missing`). A confirmed booking that loses either goes back to `in_progress` by itself |
| `POST /bookings/{id}/reopen`, `.../complete` | `bookings.write` | Confirmed only; complete after the last check-out (409 `stay_not_over`) |
| `POST /bookings/{id}/cancel` | `bookings.write` | `{reason}`; rooms go back to the blocks; the booking is then locked (409 `booking_locked`) |
| `GET /bookings/{id}/rooming-list.csv` | `bookings.read` | The rooming list for the hotel, UTF-8 with a byte-order mark; `room_id` limits it to one hotel. Cells a spreadsheet would run as formulas are prefixed with an apostrophe |

Quotes gain `booking_id`. The dashboard adds `bookings` (for `bookings.read`): counts in progress
and confirmed, rooms waiting for hotels or names, and `rooming_due` (up to five bookings whose
names are due within two weeks).

## Seeded roles

`owner`, `department_manager`, `researcher`, `sales_executive`, `sales_manager`,
`sourcing_officer`, `pricing_analyst`, `operations_agent`, `accountant`, `finance_manager`,
`hr_officer`. Permissions for modules that arrive in later phases (events, leads, hotels,
pricing, CRM, pipeline, packages, bookings, finance, HR) are already defined, so access is
settled before those screens exist.
