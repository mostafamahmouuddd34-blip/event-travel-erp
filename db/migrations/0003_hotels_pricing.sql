-- Phase 3: hotel sourcing, pricing and quotes.
--
--   hotels       the properties the agency contracts with
--   room_blocks  rooms contracted at one hotel for one event: cost, release date, attrition
--   fx_rates     exchange rates, as US dollars per one unit of the currency
--   price_rules  markup, margin floor and discount limit: one default, optionally one per event
--   quotes       versioned offers to a client on a deal, with totals in the quote currency
--   quote_lines  rooms from a block, or extra services (transfers, passes, meeting rooms)
--
-- Permissions for these modules already exist since migration 0001 (hotels.*, pricing.*,
-- packages.*). Supplier cost is only shown to holders of pricing.cost.read.

CREATE TABLE hotels (
    id            UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    name          TEXT NOT NULL CHECK (length(name) BETWEEN 1 AND 200),
    city          TEXT NOT NULL,
    country       CHAR(2) NOT NULL CHECK (country ~ '^[A-Z]{2}$'),
    address       TEXT,
    stars         SMALLINT CHECK (stars BETWEEN 1 AND 5),
    website       TEXT,
    phone         TEXT,
    email         TEXT,
    contact_name  TEXT,
    notes         TEXT,
    active        BOOLEAN NOT NULL DEFAULT TRUE,
    owner_id      UUID NOT NULL REFERENCES users(id),
    created_at    TIMESTAMPTZ NOT NULL DEFAULT now(),
    updated_at    TIMESTAMPTZ NOT NULL DEFAULT now()
);
-- The same hotel name may exist in two cities, not twice in one.
CREATE UNIQUE INDEX hotels_name_city_uk ON hotels (lower(name), lower(city));

-- ---------------------------------------------------------------------------
-- Room blocks: an allotment of rooms at one hotel for the nights around one event.
--   tentative   offered by the hotel, not signed
--   contracted  signed; the agency owes attrition on unsold rooms below the allowance
--   released    rooms handed back to the hotel; nothing more can be sold from it
-- attrition_pct is the share of rooms that may go unsold without penalty.
-- ---------------------------------------------------------------------------
CREATE TABLE room_blocks (
    id                  UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    hotel_id            UUID NOT NULL REFERENCES hotels(id),
    event_id            UUID NOT NULL REFERENCES events(id),
    room_type           TEXT NOT NULL CHECK (length(room_type) BETWEEN 1 AND 100),
    rooms               INTEGER NOT NULL CHECK (rooms BETWEEN 1 AND 10000),
    check_in            DATE NOT NULL,
    check_out           DATE NOT NULL,
    net_rate            NUMERIC(12,2) NOT NULL CHECK (net_rate >= 0),
    currency            CHAR(3) NOT NULL CHECK (currency ~ '^[A-Z]{3}$'),
    breakfast           BOOLEAN NOT NULL DEFAULT FALSE,
    distance_km         NUMERIC(6,1) CHECK (distance_km >= 0),
    release_date        DATE,
    attrition_pct       SMALLINT NOT NULL DEFAULT 0 CHECK (attrition_pct BETWEEN 0 AND 100),
    cancellation_terms  TEXT,
    status              TEXT NOT NULL DEFAULT 'tentative'
                        CHECK (status IN ('tentative', 'contracted', 'released')),
    notes               TEXT,
    owner_id            UUID NOT NULL REFERENCES users(id),
    created_at          TIMESTAMPTZ NOT NULL DEFAULT now(),
    updated_at          TIMESTAMPTZ NOT NULL DEFAULT now(),
    CONSTRAINT room_blocks_dates_ck CHECK (check_out > check_in),
    CONSTRAINT room_blocks_release_ck CHECK (release_date IS NULL OR release_date <= check_in)
);
CREATE INDEX room_blocks_event_idx ON room_blocks (event_id);
CREATE INDEX room_blocks_hotel_idx ON room_blocks (hotel_id);

-- ---------------------------------------------------------------------------
-- Pricing
-- ---------------------------------------------------------------------------
CREATE TABLE fx_rates (
    currency    CHAR(3) PRIMARY KEY CHECK (currency ~ '^[A-Z]{3}$'),
    usd_rate    NUMERIC(18,8) NOT NULL CHECK (usd_rate > 0),
    updated_by  UUID REFERENCES users(id),
    updated_at  TIMESTAMPTZ NOT NULL DEFAULT now()
);
INSERT INTO fx_rates (currency, usd_rate) VALUES ('USD', 1);

CREATE TABLE price_rules (
    id                  UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    event_id            UUID REFERENCES events(id) ON DELETE CASCADE,
    markup_pct          NUMERIC(6,2) NOT NULL CHECK (markup_pct BETWEEN 0 AND 1000),
    floor_pct           NUMERIC(5,2) NOT NULL CHECK (floor_pct BETWEEN 0 AND 99),
    discount_limit_pct  NUMERIC(5,2) NOT NULL CHECK (discount_limit_pct BETWEEN 0 AND 100),
    updated_by          UUID REFERENCES users(id),
    updated_at          TIMESTAMPTZ NOT NULL DEFAULT now()
);
-- One rule per event, and exactly one default (event_id NULL).
CREATE UNIQUE INDEX price_rules_event_uk ON price_rules (event_id) WHERE event_id IS NOT NULL;
CREATE UNIQUE INDEX price_rules_default_uk ON price_rules ((event_id IS NULL)) WHERE event_id IS NULL;
INSERT INTO price_rules (event_id, markup_pct, floor_pct, discount_limit_pct) VALUES (NULL, 20, 10, 5);

-- ---------------------------------------------------------------------------
-- Quotes: an offer on a deal. Totals are kept on the quote, recalculated by the server
-- whenever a line or the discount changes, all in the quote currency.
--   draft             being built; lines can change
--   pending_approval  discount above the limit or margin below the floor: waits for approvers
--   approved          may be sent to the client
--   sent              with the client; locked (a change makes a new version)
--   accepted          the client said yes: rooms count as sold
--   declined          the client said no
--   superseded        replaced by a newer version or by another accepted quote
-- ---------------------------------------------------------------------------
CREATE SEQUENCE quote_number_seq START 1001;

CREATE TABLE quotes (
    id                       UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    number                   INTEGER NOT NULL,
    version                  INTEGER NOT NULL DEFAULT 1 CHECK (version >= 1),
    opportunity_id           UUID NOT NULL REFERENCES opportunities(id),
    status                   TEXT NOT NULL DEFAULT 'draft'
                             CHECK (status IN ('draft', 'pending_approval', 'approved', 'sent',
                                               'accepted', 'declined', 'superseded')),
    currency                 CHAR(3) NOT NULL CHECK (currency ~ '^[A-Z]{3}$'),
    valid_until              DATE,
    discount_pct             NUMERIC(5,2) NOT NULL DEFAULT 0 CHECK (discount_pct BETWEEN 0 AND 100),
    notes                    TEXT,
    cost_total               NUMERIC(14,2) NOT NULL DEFAULT 0,
    subtotal                 NUMERIC(14,2) NOT NULL DEFAULT 0,
    discount_total           NUMERIC(14,2) NOT NULL DEFAULT 0,
    total                    NUMERIC(14,2) NOT NULL DEFAULT 0,
    -- The rule in force when the quote was submitted, kept so a later rule change does not
    -- rewrite history.
    floor_pct                NUMERIC(5,2),
    discount_limit_pct       NUMERIC(5,2),
    needs_discount_approval  BOOLEAN NOT NULL DEFAULT FALSE,
    needs_floor_approval     BOOLEAN NOT NULL DEFAULT FALSE,
    discount_approved_by     UUID REFERENCES users(id),
    floor_approved_by        UUID REFERENCES users(id),
    review_note              TEXT,
    decline_reason           TEXT,
    submitted_at             TIMESTAMPTZ,
    approved_at              TIMESTAMPTZ,
    sent_at                  TIMESTAMPTZ,
    decided_at               TIMESTAMPTZ,
    owner_id                 UUID NOT NULL REFERENCES users(id),
    created_at               TIMESTAMPTZ NOT NULL DEFAULT now(),
    updated_at               TIMESTAMPTZ NOT NULL DEFAULT now(),
    CONSTRAINT quotes_number_version_uk UNIQUE (number, version),
    CONSTRAINT quotes_decline_reason_ck CHECK (status <> 'declined' OR decline_reason IS NOT NULL)
);
CREATE INDEX quotes_opportunity_idx ON quotes (opportunity_id);
CREATE INDEX quotes_status_idx ON quotes (status);
-- A deal is won by one quote at most.
CREATE UNIQUE INDEX quotes_one_accepted_uk ON quotes (opportunity_id) WHERE status = 'accepted';

CREATE TABLE quote_lines (
    id             UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    quote_id       UUID NOT NULL REFERENCES quotes(id) ON DELETE CASCADE,
    position       INTEGER NOT NULL,
    kind           TEXT NOT NULL CHECK (kind IN ('room', 'transfer', 'pass', 'meeting', 'other')),
    room_block_id  UUID REFERENCES room_blocks(id),
    description    TEXT NOT NULL CHECK (length(description) BETWEEN 1 AND 300),
    quantity       INTEGER NOT NULL CHECK (quantity BETWEEN 1 AND 10000),
    nights         INTEGER NOT NULL DEFAULT 1 CHECK (nights BETWEEN 1 AND 365),
    -- Both in the quote currency. Room cost is converted from the block at the rate of the
    -- day the line was added, and stays locked after that.
    unit_cost      NUMERIC(12,2) NOT NULL CHECK (unit_cost >= 0),
    unit_price     NUMERIC(12,2) NOT NULL CHECK (unit_price >= 0),
    created_at     TIMESTAMPTZ NOT NULL DEFAULT now(),
    CONSTRAINT quote_lines_room_ck CHECK ((kind = 'room') = (room_block_id IS NOT NULL))
);
CREATE INDEX quote_lines_quote_idx ON quote_lines (quote_id, position);
CREATE INDEX quote_lines_block_idx ON quote_lines (room_block_id) WHERE room_block_id IS NOT NULL;

-- ---------------------------------------------------------------------------
-- Access: sales executives and managers price their quotes from list rates; managers with
-- packages.approve may also approve discounts within their reach (already granted in 0001).
-- Department managers may maintain pricing for their teams' events.
-- ---------------------------------------------------------------------------
INSERT INTO role_permissions (role_id, permission_key, scope)
SELECT id, 'packages.write', 3 FROM roles WHERE code = 'department_manager'
ON CONFLICT DO NOTHING;

-- The price rule that applies to an event: its own rule, else the default.
CREATE FUNCTION rule_for_event(e UUID) RETURNS price_rules
    LANGUAGE sql STABLE
    AS $$ SELECT * FROM price_rules WHERE event_id = e OR event_id IS NULL
          ORDER BY event_id NULLS LAST LIMIT 1 $$;

-- Converts an amount between currencies through the US dollar rates, to the cent. NULL when
-- either rate is missing.
CREATE FUNCTION fx_convert(amount NUMERIC, from_ccy CHAR(3), to_ccy CHAR(3)) RETURNS NUMERIC
    LANGUAGE sql STABLE
    AS $$ SELECT CASE WHEN from_ccy = to_ccy THEN round(amount, 2) ELSE
            (SELECT round(amount * f.usd_rate / t.usd_rate, 2) FROM fx_rates f, fx_rates t
             WHERE f.currency = from_ccy AND t.currency = to_ccy) END $$;

-- Rooms of a block in quotes, by quote status group: sold (accepted) and held (in progress).
CREATE FUNCTION block_rooms(block UUID, statuses TEXT[]) RETURNS INTEGER
    LANGUAGE sql STABLE
    AS $$ SELECT COALESCE(sum(l.quantity), 0)::int FROM quote_lines l
          JOIN quotes q ON q.id = l.quote_id
          WHERE l.room_block_id = block AND q.status = ANY(statuses) $$;
