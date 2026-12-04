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

## Conventions

- Primary keys: UUID for business records (`gen_random_uuid()`), small serials for reference data.
- Timestamps: `timestamptz`, stored in UTC; the API returns ISO 8601 with `Z`.
- Money (from Phase 2): `numeric(14,2)` plus a currency code column; never floating point.
- Every table that people edit gets an audit record per change, written in the same transaction.

## Backups

Use the managed database's point-in-time recovery in production. For a self-hosted database,
take nightly `pg_dump` backups and test a restore monthly.
