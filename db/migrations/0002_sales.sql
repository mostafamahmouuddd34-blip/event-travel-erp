-- Phase 2: the sales core. Events (exhibitions and trade shows), CRM (companies and contacts),
-- leads, opportunities (the sales pipeline) and activities (calls, emails, meetings, notes,
-- follow-up tasks). Permissions for these modules already exist since migration 0001.
--
-- Record visibility follows the owner: a scope of own / team / department / all is applied to
-- the record's owner_id (see docs/architecture.md). Contacts follow their company; activities
-- follow the record they belong to.

-- ---------------------------------------------------------------------------
-- Events: the exhibitions the agency sells travel for.
--   draft     found by research, not yet open for sourcing and sales
--   approved  open: hotels are sourced and sales can sell it
--   archived  finished or dropped
-- ---------------------------------------------------------------------------
CREATE TABLE events (
    id                   UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    name                 TEXT NOT NULL CHECK (length(name) BETWEEN 1 AND 200),
    industry             TEXT,
    city                 TEXT NOT NULL,
    country              CHAR(2) NOT NULL CHECK (country ~ '^[A-Z]{2}$'),
    venue                TEXT,
    start_date           DATE NOT NULL,
    end_date             DATE NOT NULL,
    website              TEXT,
    organizer            TEXT,
    expected_visitors    INTEGER CHECK (expected_visitors >= 0),
    expected_exhibitors  INTEGER CHECK (expected_exhibitors >= 0),
    status               TEXT NOT NULL DEFAULT 'draft'
                         CHECK (status IN ('draft', 'approved', 'archived')),
    notes                TEXT,
    owner_id             UUID NOT NULL REFERENCES users(id),
    approved_by          UUID REFERENCES users(id),
    approved_at          TIMESTAMPTZ,
    created_at           TIMESTAMPTZ NOT NULL DEFAULT now(),
    updated_at           TIMESTAMPTZ NOT NULL DEFAULT now(),
    CONSTRAINT events_dates_ck CHECK (end_date >= start_date)
);
CREATE INDEX events_start_idx ON events (start_date);
CREATE INDEX events_status_idx ON events (status);
CREATE UNIQUE INDEX events_name_start_uk ON events (lower(name), start_date);

-- ---------------------------------------------------------------------------
-- CRM: client companies and the people there.
-- ---------------------------------------------------------------------------
CREATE TABLE companies (
    id          UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    name        TEXT NOT NULL CHECK (length(name) BETWEEN 1 AND 200),
    industry    TEXT,
    country     CHAR(2) CHECK (country ~ '^[A-Z]{2}$'),
    city        TEXT,
    website     TEXT,
    phone       TEXT,
    email       TEXT,
    notes       TEXT,
    owner_id    UUID NOT NULL REFERENCES users(id),
    created_at  TIMESTAMPTZ NOT NULL DEFAULT now(),
    updated_at  TIMESTAMPTZ NOT NULL DEFAULT now()
);
-- One record per client: a second "ACME GmbH" is a duplicate, whatever the letter case.
CREATE UNIQUE INDEX companies_name_uk ON companies (lower(name));
CREATE INDEX companies_owner_idx ON companies (owner_id);

CREATE TABLE contacts (
    id           UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    company_id   UUID NOT NULL REFERENCES companies(id) ON DELETE CASCADE,
    full_name    TEXT NOT NULL CHECK (length(full_name) BETWEEN 1 AND 200),
    job_title    TEXT,
    email        TEXT,
    phone        TEXT,
    locale       TEXT NOT NULL DEFAULT 'en' CHECK (locale IN ('en', 'ar')),
    is_primary   BOOLEAN NOT NULL DEFAULT FALSE,
    notes        TEXT,
    created_at   TIMESTAMPTZ NOT NULL DEFAULT now(),
    updated_at   TIMESTAMPTZ NOT NULL DEFAULT now()
);
CREATE INDEX contacts_company_idx ON contacts (company_id);
CREATE UNIQUE INDEX contacts_email_uk ON contacts (company_id, lower(email)) WHERE email IS NOT NULL;

-- ---------------------------------------------------------------------------
-- Opportunities: a deal with a company, usually for one event.
--   prospecting -> proposal -> negotiation -> won | lost
-- ---------------------------------------------------------------------------
CREATE TABLE opportunities (
    id               UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    title            TEXT NOT NULL CHECK (length(title) BETWEEN 1 AND 200),
    company_id       UUID NOT NULL REFERENCES companies(id),
    contact_id       UUID REFERENCES contacts(id) ON DELETE SET NULL,
    event_id         UUID REFERENCES events(id),
    stage            TEXT NOT NULL DEFAULT 'prospecting'
                     CHECK (stage IN ('prospecting', 'proposal', 'negotiation', 'won', 'lost')),
    estimated_value  NUMERIC(14, 2) NOT NULL DEFAULT 0 CHECK (estimated_value >= 0),
    currency         CHAR(3) NOT NULL DEFAULT 'USD' CHECK (currency ~ '^[A-Z]{3}$'),
    rooms            INTEGER CHECK (rooms >= 0),
    nights           INTEGER CHECK (nights >= 0),
    expected_close   DATE,
    lost_reason      TEXT,
    closed_at        TIMESTAMPTZ,
    notes            TEXT,
    owner_id         UUID NOT NULL REFERENCES users(id),
    created_at       TIMESTAMPTZ NOT NULL DEFAULT now(),
    updated_at       TIMESTAMPTZ NOT NULL DEFAULT now(),
    CONSTRAINT opportunities_lost_reason_ck CHECK (stage <> 'lost' OR lost_reason IS NOT NULL),
    CONSTRAINT opportunities_closed_ck CHECK ((stage IN ('won', 'lost')) = (closed_at IS NOT NULL))
);
CREATE INDEX opportunities_owner_idx ON opportunities (owner_id);
CREATE INDEX opportunities_company_idx ON opportunities (company_id);
CREATE INDEX opportunities_event_idx ON opportunities (event_id);
CREATE INDEX opportunities_stage_idx ON opportunities (stage);

-- ---------------------------------------------------------------------------
-- Leads: a company that might buy, before it is a qualified client.
--   new -> contacted -> qualified -> converted   (or disqualified, with a reason)
-- An unassigned lead (owner_id NULL) sits in the pool for a manager to hand out.
-- ---------------------------------------------------------------------------
CREATE TABLE leads (
    id                   UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    company_name         TEXT NOT NULL CHECK (length(company_name) BETWEEN 1 AND 200),
    contact_name         TEXT,
    contact_title        TEXT,
    contact_email        TEXT,
    contact_phone        TEXT,
    country              CHAR(2) CHECK (country ~ '^[A-Z]{2}$'),
    industry             TEXT,
    website              TEXT,
    event_id             UUID REFERENCES events(id),
    source               TEXT NOT NULL DEFAULT 'research'
                         CHECK (source IN ('research', 'exhibitor_list', 'referral', 'website',
                                           'inbound', 'import', 'other')),
    status               TEXT NOT NULL DEFAULT 'new'
                         CHECK (status IN ('new', 'contacted', 'qualified', 'disqualified',
                                           'converted')),
    disqualify_reason    TEXT,
    notes                TEXT,
    owner_id             UUID REFERENCES users(id),
    created_by           UUID NOT NULL REFERENCES users(id),
    company_id           UUID REFERENCES companies(id),
    opportunity_id       UUID REFERENCES opportunities(id),
    converted_at         TIMESTAMPTZ,
    created_at           TIMESTAMPTZ NOT NULL DEFAULT now(),
    updated_at           TIMESTAMPTZ NOT NULL DEFAULT now(),
    CONSTRAINT leads_disqualify_ck CHECK (status <> 'disqualified' OR disqualify_reason IS NOT NULL),
    CONSTRAINT leads_converted_ck CHECK ((status = 'converted') = (converted_at IS NOT NULL))
);
CREATE INDEX leads_owner_idx ON leads (owner_id);
CREATE INDEX leads_event_idx ON leads (event_id);
CREATE INDEX leads_status_idx ON leads (status);
-- The same company for the same event is a duplicate lead (open leads only).
CREATE UNIQUE INDEX leads_company_event_uk ON leads (lower(company_name), event_id)
    WHERE event_id IS NOT NULL AND status NOT IN ('disqualified', 'converted');

ALTER TABLE opportunities ADD COLUMN lead_id UUID REFERENCES leads(id);

-- ---------------------------------------------------------------------------
-- Activities: the timeline of a lead, company or opportunity. A task has a due date and is
-- done when done_at is set; owner_id is who must do it.
-- ---------------------------------------------------------------------------
CREATE TABLE activities (
    id           UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    entity_type  TEXT NOT NULL CHECK (entity_type IN ('lead', 'company', 'opportunity')),
    entity_id    UUID NOT NULL,
    kind         TEXT NOT NULL CHECK (kind IN ('call', 'email', 'meeting', 'note', 'task')),
    subject      TEXT NOT NULL CHECK (length(subject) BETWEEN 1 AND 200),
    body         TEXT,
    due_at       TIMESTAMPTZ,
    done_at      TIMESTAMPTZ,
    owner_id     UUID NOT NULL REFERENCES users(id),
    created_by   UUID NOT NULL REFERENCES users(id),
    created_at   TIMESTAMPTZ NOT NULL DEFAULT now(),
    updated_at   TIMESTAMPTZ NOT NULL DEFAULT now()
);
CREATE INDEX activities_entity_idx ON activities (entity_type, entity_id, created_at DESC);
CREATE INDEX activities_open_tasks_idx ON activities (owner_id, due_at)
    WHERE kind = 'task' AND done_at IS NULL;

-- ---------------------------------------------------------------------------
-- Access: department managers may also maintain the event calendar.
-- ---------------------------------------------------------------------------
INSERT INTO role_permissions (role_id, permission_key, scope)
SELECT id, 'events.write', 4 FROM roles WHERE code = 'department_manager'
ON CONFLICT DO NOTHING;

-- ISO 8601 UTC text for API responses, e.g. 2026-03-01T09:00:00Z.
CREATE FUNCTION iso_utc(ts TIMESTAMPTZ) RETURNS TEXT
    LANGUAGE sql IMMUTABLE PARALLEL SAFE
    AS $$ SELECT to_char(ts AT TIME ZONE 'UTC', 'YYYY-MM-DD"T"HH24:MI:SS"Z"') $$;
