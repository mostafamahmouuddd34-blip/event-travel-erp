-- Phase 0 foundation: departments, users, roles, permissions, sessions, audit log.
-- Applied by tools/migrate.sh inside a single transaction.

CREATE EXTENSION IF NOT EXISTS pgcrypto;

-- ---------------------------------------------------------------------------
-- Organisation
-- ---------------------------------------------------------------------------
CREATE TABLE departments (
    id          SMALLSERIAL PRIMARY KEY,
    code        TEXT NOT NULL UNIQUE,
    name_en     TEXT NOT NULL,
    name_ar     TEXT NOT NULL,
    created_at  TIMESTAMPTZ NOT NULL DEFAULT now()
);

CREATE TABLE users (
    id              UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    email           TEXT NOT NULL,
    full_name       TEXT NOT NULL,
    department_id   SMALLINT REFERENCES departments(id),
    manager_id      UUID REFERENCES users(id),
    locale          TEXT NOT NULL DEFAULT 'en' CHECK (locale IN ('en', 'ar')),
    password_hash   TEXT NOT NULL,
    is_active       BOOLEAN NOT NULL DEFAULT TRUE,
    failed_logins   INTEGER NOT NULL DEFAULT 0,
    locked_until    TIMESTAMPTZ,
    last_login_at   TIMESTAMPTZ,
    created_at      TIMESTAMPTZ NOT NULL DEFAULT now(),
    updated_at      TIMESTAMPTZ NOT NULL DEFAULT now()
);
CREATE UNIQUE INDEX users_email_lower_uk ON users (lower(email));
CREATE INDEX users_department_idx ON users (department_id);
CREATE INDEX users_manager_idx ON users (manager_id);

-- ---------------------------------------------------------------------------
-- Role-based access control
--   permission = what action on which module
--   scope      = which records: 1 own, 2 team, 3 department, 4 all
-- ---------------------------------------------------------------------------
CREATE TABLE permissions (
    key          TEXT PRIMARY KEY,
    module       TEXT NOT NULL,
    description  TEXT NOT NULL
);

CREATE TABLE roles (
    id           SMALLSERIAL PRIMARY KEY,
    code         TEXT NOT NULL UNIQUE,
    name         TEXT NOT NULL,
    description  TEXT NOT NULL DEFAULT '',
    is_system    BOOLEAN NOT NULL DEFAULT FALSE,
    created_at   TIMESTAMPTZ NOT NULL DEFAULT now()
);

CREATE TABLE role_permissions (
    role_id         SMALLINT NOT NULL REFERENCES roles(id) ON DELETE CASCADE,
    permission_key  TEXT NOT NULL REFERENCES permissions(key) ON DELETE CASCADE,
    scope           SMALLINT NOT NULL CHECK (scope BETWEEN 1 AND 4),
    PRIMARY KEY (role_id, permission_key)
);

CREATE TABLE user_roles (
    user_id  UUID NOT NULL REFERENCES users(id) ON DELETE CASCADE,
    role_id  SMALLINT NOT NULL REFERENCES roles(id) ON DELETE CASCADE,
    PRIMARY KEY (user_id, role_id)
);

-- ---------------------------------------------------------------------------
-- Sessions: opaque bearer tokens, only the SHA-256 of the token is stored.
-- ---------------------------------------------------------------------------
CREATE TABLE sessions (
    id          UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    user_id     UUID NOT NULL REFERENCES users(id) ON DELETE CASCADE,
    token_hash  TEXT NOT NULL UNIQUE,
    created_at  TIMESTAMPTZ NOT NULL DEFAULT now(),
    expires_at  TIMESTAMPTZ NOT NULL,
    revoked_at  TIMESTAMPTZ,
    ip          TEXT,
    user_agent  TEXT
);
CREATE INDEX sessions_user_idx ON sessions (user_id);

-- ---------------------------------------------------------------------------
-- Audit trail: append-only record of every change.
-- ---------------------------------------------------------------------------
CREATE TABLE audit_log (
    id             BIGSERIAL PRIMARY KEY,
    occurred_at    TIMESTAMPTZ NOT NULL DEFAULT now(),
    actor_user_id  UUID REFERENCES users(id),
    action         TEXT NOT NULL,
    entity_type    TEXT NOT NULL,
    entity_id      TEXT,
    before_data    JSONB,
    after_data     JSONB,
    ip             TEXT
);
CREATE INDEX audit_entity_idx ON audit_log (entity_type, entity_id, occurred_at DESC);
CREATE INDEX audit_actor_idx ON audit_log (actor_user_id, occurred_at DESC);

CREATE FUNCTION audit_log_is_append_only() RETURNS trigger AS $$
BEGIN
    RAISE EXCEPTION 'audit_log is append-only';
END;
$$ LANGUAGE plpgsql;

CREATE TRIGGER audit_log_no_update BEFORE UPDATE OR DELETE ON audit_log
    FOR EACH ROW EXECUTE FUNCTION audit_log_is_append_only();

-- ---------------------------------------------------------------------------
-- Seed data
-- ---------------------------------------------------------------------------
INSERT INTO departments (code, name_en, name_ar) VALUES
    ('management', 'Management',            'الإدارة'),
    ('research',   'Research',              'البحث'),
    ('leads',      'Lead Generation',       'توليد العملاء المحتملين'),
    ('hotels',     'Hotel Sourcing',        'التعاقد مع الفنادق'),
    ('pricing',    'Pricing',               'التسعير'),
    ('sales',      'Sales',                 'المبيعات'),
    ('operations', 'Operations',            'العمليات'),
    ('finance',    'Finance',               'المالية'),
    ('hr',         'HR and Administration', 'الموارد البشرية والإدارة');

INSERT INTO permissions (key, module, description) VALUES
    ('users.read',                 'admin',    'View staff accounts'),
    ('users.manage',               'admin',    'Create and edit staff accounts and their roles'),
    ('roles.read',                 'admin',    'View roles and their permissions'),
    ('audit.read',                 'admin',    'View the audit trail'),
    ('events.read',                'events',   'View exhibitions and trade shows'),
    ('events.write',               'events',   'Create and edit events'),
    ('events.approve',             'events',   'Approve an event for sourcing and sales'),
    ('leads.read',                 'leads',    'View leads'),
    ('leads.write',                'leads',    'Create, import and edit leads'),
    ('leads.assign',               'leads',    'Assign and reassign leads'),
    ('hotels.read',                'hotels',   'View hotels and room blocks'),
    ('hotels.write',               'hotels',   'Create hotels, contracts and room blocks'),
    ('pricing.read',               'pricing',  'View sell prices and rate cards'),
    ('pricing.cost.read',          'pricing',  'View supplier cost and margins'),
    ('pricing.write',              'pricing',  'Edit price rules and rate cards'),
    ('pricing.discount.approve',   'pricing',  'Approve discounts above the limit'),
    ('pricing.floor.approve',      'pricing',  'Approve quotes below the margin floor'),
    ('crm.read',                   'crm',      'View companies and contacts'),
    ('crm.write',                  'crm',      'Create and edit companies, contacts and activities'),
    ('pipeline.read',              'pipeline', 'View opportunities'),
    ('pipeline.write',             'pipeline', 'Create and edit opportunities'),
    ('packages.read',              'packages', 'View packages and quotes'),
    ('packages.write',             'packages', 'Build packages and quotes'),
    ('packages.approve',           'packages', 'Approve quotes'),
    ('bookings.read',              'bookings', 'View bookings and rooming lists'),
    ('bookings.write',             'bookings', 'Create and change bookings'),
    ('finance.read',               'finance',  'View invoices and payments'),
    ('finance.write',              'finance',  'Issue invoices and record payments'),
    ('finance.refund.approve',     'finance',  'Approve refunds and write-offs'),
    ('hr.read',                    'hr',       'View employee records'),
    ('hr.write',                   'hr',       'Edit employee records, targets and leave');

INSERT INTO roles (code, name, description, is_system) VALUES
    ('owner',              'Owner / General Manager', 'Full access to everything',                         TRUE),
    ('department_manager', 'Department Manager',      'Runs one department',                               TRUE),
    ('researcher',         'Researcher',              'Finds events and builds lead lists',                TRUE),
    ('sales_executive',    'Sales Executive',         'Works own leads, opportunities and quotes',         TRUE),
    ('sales_manager',      'Sales Manager',           'Leads the sales team and approves discounts',       TRUE),
    ('sourcing_officer',   'Sourcing Officer',        'Contracts hotels and room blocks',                  TRUE),
    ('pricing_analyst',    'Pricing Analyst',         'Maintains price rules and rate cards',              TRUE),
    ('operations_agent',   'Operations Agent',        'Runs bookings, rooming lists and confirmations',    TRUE),
    ('accountant',         'Accountant',              'Invoices, payments and supplier bills',             TRUE),
    ('finance_manager',    'Finance Manager',         'Approves margin exceptions, refunds and write-offs',TRUE),
    ('hr_officer',         'HR Officer',              'Maintains employee records',                        TRUE);

-- Owner: every permission, all records.
INSERT INTO role_permissions (role_id, permission_key, scope)
SELECT r.id, p.key, 4 FROM roles r CROSS JOIN permissions p WHERE r.code = 'owner';

-- The matrix from the design doc. Scope: 1 own, 2 team, 3 department, 4 all.
INSERT INTO role_permissions (role_id, permission_key, scope)
SELECT r.id, m.perm, m.scope
FROM (VALUES
    ('department_manager', 'users.read', 3), ('department_manager', 'roles.read', 4),
    ('department_manager', 'events.read', 4), ('department_manager', 'leads.read', 3),
    ('department_manager', 'leads.write', 3), ('department_manager', 'leads.assign', 3),
    ('department_manager', 'hotels.read', 3), ('department_manager', 'hotels.write', 3),
    ('department_manager', 'pricing.read', 4), ('department_manager', 'pricing.discount.approve', 3),
    ('department_manager', 'crm.read', 3), ('department_manager', 'crm.write', 3),
    ('department_manager', 'pipeline.read', 3), ('department_manager', 'pipeline.write', 3),
    ('department_manager', 'packages.read', 3), ('department_manager', 'packages.approve', 3),
    ('department_manager', 'bookings.read', 3), ('department_manager', 'bookings.write', 3),
    ('department_manager', 'finance.read', 3), ('department_manager', 'hr.read', 3),
    ('department_manager', 'audit.read', 3),

    ('researcher', 'events.read', 4), ('researcher', 'events.write', 4),
    ('researcher', 'leads.read', 4), ('researcher', 'leads.write', 4),
    ('researcher', 'hotels.read', 4), ('researcher', 'crm.read', 4),

    ('sales_executive', 'events.read', 4), ('sales_executive', 'leads.read', 1),
    ('sales_executive', 'leads.write', 1), ('sales_executive', 'hotels.read', 4),
    ('sales_executive', 'pricing.read', 4), ('sales_executive', 'crm.read', 1),
    ('sales_executive', 'crm.write', 1), ('sales_executive', 'pipeline.read', 1),
    ('sales_executive', 'pipeline.write', 1), ('sales_executive', 'packages.read', 1),
    ('sales_executive', 'packages.write', 1), ('sales_executive', 'bookings.read', 1),
    ('sales_executive', 'finance.read', 1),

    ('sales_manager', 'users.read', 2), ('sales_manager', 'events.read', 4),
    ('sales_manager', 'leads.read', 2), ('sales_manager', 'leads.write', 2),
    ('sales_manager', 'leads.assign', 2), ('sales_manager', 'hotels.read', 4),
    ('sales_manager', 'pricing.read', 4), ('sales_manager', 'pricing.discount.approve', 2),
    ('sales_manager', 'crm.read', 2), ('sales_manager', 'crm.write', 2),
    ('sales_manager', 'pipeline.read', 2), ('sales_manager', 'pipeline.write', 2),
    ('sales_manager', 'packages.read', 2), ('sales_manager', 'packages.write', 2),
    ('sales_manager', 'packages.approve', 2), ('sales_manager', 'bookings.read', 2),
    ('sales_manager', 'finance.read', 2),

    ('sourcing_officer', 'events.read', 4), ('sourcing_officer', 'hotels.read', 4),
    ('sourcing_officer', 'hotels.write', 4), ('sourcing_officer', 'pricing.read', 4),
    ('sourcing_officer', 'pricing.cost.read', 4), ('sourcing_officer', 'crm.read', 4),
    ('sourcing_officer', 'packages.read', 4), ('sourcing_officer', 'bookings.read', 4),
    ('sourcing_officer', 'finance.read', 4),

    ('pricing_analyst', 'events.read', 4), ('pricing_analyst', 'hotels.read', 4),
    ('pricing_analyst', 'pricing.read', 4), ('pricing_analyst', 'pricing.cost.read', 4),
    ('pricing_analyst', 'pricing.write', 4), ('pricing_analyst', 'crm.read', 4),
    ('pricing_analyst', 'pipeline.read', 4), ('pricing_analyst', 'packages.read', 4),
    ('pricing_analyst', 'finance.read', 4),

    ('operations_agent', 'events.read', 4), ('operations_agent', 'hotels.read', 4),
    ('operations_agent', 'crm.read', 4), ('operations_agent', 'packages.read', 4),
    ('operations_agent', 'bookings.read', 4), ('operations_agent', 'bookings.write', 4),

    ('accountant', 'hotels.read', 4), ('accountant', 'pricing.read', 4),
    ('accountant', 'pricing.cost.read', 4), ('accountant', 'crm.read', 4),
    ('accountant', 'pipeline.read', 4), ('accountant', 'packages.read', 4),
    ('accountant', 'bookings.read', 4), ('accountant', 'finance.read', 4),
    ('accountant', 'finance.write', 4),

    ('finance_manager', 'hotels.read', 4), ('finance_manager', 'pricing.read', 4),
    ('finance_manager', 'pricing.cost.read', 4), ('finance_manager', 'pricing.floor.approve', 4),
    ('finance_manager', 'crm.read', 4), ('finance_manager', 'pipeline.read', 4),
    ('finance_manager', 'packages.read', 4), ('finance_manager', 'bookings.read', 4),
    ('finance_manager', 'finance.read', 4), ('finance_manager', 'finance.write', 4),
    ('finance_manager', 'finance.refund.approve', 4), ('finance_manager', 'hr.read', 4),
    ('finance_manager', 'audit.read', 4),

    ('hr_officer', 'users.read', 4), ('hr_officer', 'hr.read', 4), ('hr_officer', 'hr.write', 4)
) AS m(role_code, perm, scope)
JOIN roles r ON r.code = m.role_code;
