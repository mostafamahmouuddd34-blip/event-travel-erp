-- Phase 4: booking operations.
--
--   bookings        one per accepted quote: what operations deliver for the client
--   booking_rooms   the rooms taken from each block, with the hotel's confirmation number
--   booking_guests  the rooming list: who sleeps in which room, and when
--
-- A booking is made automatically when the client accepts a quote. From then on the rooms a
-- block has sold are the rooms in bookings that are not cancelled, so cancelling a booking, or
-- giving rooms back, frees them for other quotes. Permissions bookings.read and bookings.write
-- exist since migration 0001.

CREATE SEQUENCE booking_number_seq START 2001;

CREATE TABLE bookings (
    id              UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    number          INTEGER NOT NULL UNIQUE DEFAULT nextval('booking_number_seq'),
    quote_id        UUID NOT NULL UNIQUE REFERENCES quotes(id),
    opportunity_id  UUID NOT NULL REFERENCES opportunities(id),
    -- in_progress: rooms and names being sorted out; confirmed: every room confirmed by the
    -- hotel and every room named; completed: the guests have checked out; cancelled: rooms freed.
    status          TEXT NOT NULL DEFAULT 'in_progress'
                    CHECK (status IN ('in_progress', 'confirmed', 'completed', 'cancelled')),
    -- The operations agent running it. Who may see it follows the deal owner, like quotes.
    assignee_id     UUID REFERENCES users(id),
    notes           TEXT CHECK (length(notes) <= 10000),
    cancel_reason   TEXT CHECK (length(cancel_reason) <= 1000),
    confirmed_at    TIMESTAMPTZ,
    cancelled_at    TIMESTAMPTZ,
    completed_at    TIMESTAMPTZ,
    created_by      UUID REFERENCES users(id),
    created_at      TIMESTAMPTZ NOT NULL DEFAULT now(),
    updated_at      TIMESTAMPTZ NOT NULL DEFAULT now(),
    CONSTRAINT bookings_cancel_reason_ck CHECK (status <> 'cancelled' OR cancel_reason IS NOT NULL)
);
CREATE INDEX bookings_opportunity_idx ON bookings (opportunity_id);
CREATE INDEX bookings_status_idx ON bookings (status, created_at DESC);
CREATE INDEX bookings_assignee_idx ON bookings (assignee_id) WHERE assignee_id IS NOT NULL;

CREATE TABLE booking_rooms (
    id               UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    booking_id       UUID NOT NULL REFERENCES bookings(id) ON DELETE CASCADE,
    room_block_id    UUID NOT NULL REFERENCES room_blocks(id),
    rooms            INTEGER NOT NULL CHECK (rooms BETWEEN 0 AND 10000),
    -- Guests a room takes: 1 single, 2 double or twin, 3 triple, 4 family.
    occupancy        SMALLINT NOT NULL DEFAULT 2 CHECK (occupancy BETWEEN 1 AND 4),
    confirmation_no  TEXT CHECK (length(confirmation_no) BETWEEN 1 AND 100),
    confirmed_at     TIMESTAMPTZ,
    created_at       TIMESTAMPTZ NOT NULL DEFAULT now(),
    updated_at       TIMESTAMPTZ NOT NULL DEFAULT now(),
    UNIQUE (booking_id, room_block_id)
);
CREATE INDEX booking_rooms_block_idx ON booking_rooms (room_block_id);

CREATE TABLE booking_guests (
    id               UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    booking_id       UUID NOT NULL REFERENCES bookings(id) ON DELETE CASCADE,
    -- Unassigned guests have no room yet; room_no says which of the block's rooms they share.
    booking_room_id  UUID REFERENCES booking_rooms(id) ON DELETE SET NULL,
    room_no          INTEGER CHECK (room_no BETWEEN 1 AND 10000),
    full_name        TEXT NOT NULL CHECK (length(full_name) BETWEEN 1 AND 200),
    email            TEXT,
    phone            TEXT,
    nationality      CHAR(2) CHECK (nationality ~ '^[A-Z]{2}$'),
    -- Empty means the block's own dates.
    arrival          DATE,
    departure        DATE,
    requests         TEXT CHECK (length(requests) <= 1000),
    created_at       TIMESTAMPTZ NOT NULL DEFAULT now(),
    updated_at       TIMESTAMPTZ NOT NULL DEFAULT now(),
    CONSTRAINT booking_guests_room_ck CHECK ((booking_room_id IS NULL) = (room_no IS NULL)),
    CONSTRAINT booking_guests_dates_ck CHECK (arrival IS NULL OR departure IS NULL OR departure > arrival)
);
CREATE INDEX booking_guests_booking_idx ON booking_guests (booking_id, full_name);
CREATE INDEX booking_guests_room_idx ON booking_guests (booking_room_id, room_no);

-- Bookings for quotes accepted before this migration, so their rooms stay sold.
INSERT INTO bookings (quote_id, opportunity_id, created_by, created_at)
SELECT q.id, q.opportunity_id, q.owner_id, COALESCE(q.decided_at, q.updated_at)
FROM quotes q WHERE q.status = 'accepted'
ORDER BY COALESCE(q.decided_at, q.updated_at);

INSERT INTO booking_rooms (booking_id, room_block_id, rooms)
SELECT b.id, l.room_block_id, sum(l.quantity)
FROM bookings b JOIN quote_lines l ON l.quote_id = b.quote_id
WHERE l.room_block_id IS NOT NULL
GROUP BY b.id, l.room_block_id;

-- Rooms of a block by quote status group, as before, except that sold rooms ('accepted') are
-- now the rooms in bookings that are not cancelled.
CREATE OR REPLACE FUNCTION block_rooms(block UUID, statuses TEXT[]) RETURNS INTEGER
    LANGUAGE sql STABLE
    AS $$ SELECT (SELECT COALESCE(sum(l.quantity), 0) FROM quote_lines l
                  JOIN quotes q ON q.id = l.quote_id
                  WHERE l.room_block_id = block AND q.status <> 'accepted' AND q.status = ANY(statuses))
               + CASE WHEN 'accepted' = ANY(statuses) THEN
                   (SELECT COALESCE(sum(br.rooms), 0) FROM booking_rooms br
                    JOIN bookings bk ON bk.id = br.booking_id
                    WHERE br.room_block_id = block AND bk.status <> 'cancelled')
                 ELSE 0 END $$;
