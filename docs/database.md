# Database

PostgreSQL 16. Schema changes live in `db/migrations/` as numbered SQL files. `tools/migrate.sh`
applies each file once, inside a transaction, and records it in `schema_migrations`. Never edit an
applied migration; add a new one.

## Tables (migration 0001)

| Table | Purpose | Notes |
| --- | --- | --- |
| `departments` | Organisation units | `code` is stable; names in English and Arabic |
| `users` | Staff accounts | Email unique case-insensitively; `manager_id` defines teams; `locale` is `en` or `ar`; Argon2id `password_hash`; lockout fields |
| `permissions` | Every permission key the system knows | Includes keys for modules not built yet |
| `roles` | Named permission sets | `is_system` marks the 11 seeded roles |
| `role_permissions` | Role → permission with scope 1–4 | |
| `user_roles` | User → role | A user may hold several roles |
| `sessions` | Signed-in sessions | Stores only SHA-256 of the token; expired/revoked rows purged after 7 days |
| `audit_log` | Every change and sign-in event | Append-only: a trigger rejects UPDATE and DELETE; `before_data` / `after_data` as JSONB |

## Tables (migration 0002, sales core)

| Table | Purpose | Notes |
| --- | --- | --- |
| `events` | Exhibitions and trade shows | `status` draft / approved / archived; `end_date >= start_date`; unique per name and start date |
| `companies` | Client companies (CRM) | Name unique ignoring case; `owner_id` decides visibility |
| `contacts` | People at a client | Belong to a company; at most one `is_primary` (kept by the API); email unique per company |
| `leads` | Prospects before they are clients | `status` new / contacted / qualified / disqualified (needs reason) / converted; `owner_id` NULL = unassigned pool; one open lead per company and event |
| `opportunities` | Deals in the pipeline | `stage` prospecting / proposal / negotiation / won / lost (needs reason); `closed_at` set exactly when won or lost; money `numeric(14,2)` + `currency` |
| `activities` | Calls, emails, meetings, notes and tasks | Attached to a lead, company or opportunity; open tasks indexed by owner and due date |

Migration 0002 also adds `iso_utc(timestamptz)` for API timestamps and lets department managers
maintain the event calendar (`events.write`).

## Tables (migration 0003, hotels, pricing and quotes)

| Table | Purpose | Notes |
| --- | --- | --- |
| `hotels` | Hotels the agency contracts | Unique per name and city; inactive hotels take no new blocks |
| `room_blocks` | Rooms contracted at a hotel for an event | `status` tentative / contracted / released; `net_rate numeric(12,2)` + `currency`; `attrition_pct` allowance; release date on or before check-in |
| `fx_rates` | Exchange rates | US dollars per unit; USD = 1 |
| `price_rules` | Markup, margin floor, discount limit | One default (`event_id` NULL) and at most one per event |
| `quotes` | Versioned offers on a deal | `number` + `version` unique; totals stored and recalculated by the server; one `accepted` quote per deal; declined needs a reason; the rule in force is copied at submit |
| `quote_lines` | Rooms (from a block) or services | `unit_cost` and `unit_price` in the quote currency, cost locked when added |

Helper functions: `rule_for_event(uuid)`, `fx_convert(amount, from, to)` and
`block_rooms(block, statuses[])` (rooms of a block in quotes of the given statuses).

## Tables (migration 0004, bookings)

| Table | Purpose | Notes |
| --- | --- | --- |
| `bookings` | One per accepted quote | `number` from 2001; `status` in_progress / confirmed / completed / cancelled (cancelled needs a reason); `assignee_id` is the operations agent |
| `booking_rooms` | Rooms taken from each block | Unique per booking and block; `rooms` may drop to 0 (all given back); `occupancy` 1-4; `confirmation_no` and `confirmed_at` from the hotel |
| `booking_guests` | The rooming list | `booking_room_id` and `room_no` together or not at all; empty `arrival` / `departure` mean the block's dates |

Migration 0004 opens bookings for quotes accepted before it, and redefines `block_rooms` so
that sold rooms (`'accepted'`) are the rooms in bookings that are not cancelled.

## Conventions

- Primary keys: UUID for business records (`gen_random_uuid()`), small serials for reference data.
- Timestamps: `timestamptz`, stored in UTC; the API returns ISO 8601 with `Z`.
- Money: `numeric(14,2)` plus a currency code column; never floating point. The API sends it as text.
- Every table that people edit gets an audit record per change, written in the same transaction.

## Backups

Use the managed database's point-in-time recovery in production. For a self-hosted database,
take nightly `pg_dump` backups and test a restore monthly.
