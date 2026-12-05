-- Phase 5: the agency's own workflow and staff permissions.
--
--   bookings      Sales now creates the booking once the client has paid; it waits as
--                 'pending' until the booking team picks it up ('processing'). Payment status,
--                 amount paid, expected guests and special requests are recorded on it.
--   hotels        state and postal code, for US addresses.
--   users         username (sign in with it or the email), job title, and a flag that makes
--                 the person choose a new password after an administrator reset it.
--   permissions   every module now has separate View / Create / Edit / Delete / Approve /
--                 Assign keys where the system has such an action; each key says which.
--   roles         editable: custom roles can be added, renamed, changed and removed.
--   user_permissions  extra access given to one employee on top of their roles.
--
-- Nobody loses access they had: every role that could create records through a '.write'
-- key gets the matching '.create' key with the same reach.

-- ---------------------------------------------------------------------------
-- Bookings
-- ---------------------------------------------------------------------------
ALTER TABLE bookings DROP CONSTRAINT bookings_status_check;
UPDATE bookings SET status = 'processing' WHERE status = 'in_progress';
ALTER TABLE bookings
    ALTER COLUMN status SET DEFAULT 'pending',
    ADD CONSTRAINT bookings_status_check
        CHECK (status IN ('pending', 'processing', 'confirmed', 'completed', 'cancelled')),
    ADD COLUMN payment_status TEXT NOT NULL DEFAULT 'unpaid'
        CHECK (payment_status IN ('unpaid', 'deposit', 'paid', 'refunded')),
    ADD COLUMN amount_paid NUMERIC(12, 2) NOT NULL DEFAULT 0 CHECK (amount_paid >= 0),
    ADD COLUMN guests_expected INTEGER CHECK (guests_expected BETWEEN 1 AND 100000),
    ADD COLUMN special_requests TEXT CHECK (length(special_requests) <= 10000),
    ADD COLUMN started_at TIMESTAMPTZ,
    -- Sample records shown for demonstration, never real business.
    ADD COLUMN is_demo BOOLEAN NOT NULL DEFAULT FALSE;

UPDATE bookings SET started_at = created_at WHERE status <> 'pending';

-- Rooms of a block by quote status group. Sold rooms ('accepted') are the rooms of accepted
-- quotes that have no booking yet, plus the rooms in bookings that are not cancelled. The
-- first part keeps rooms held between the client's yes and Sales creating the booking.
CREATE OR REPLACE FUNCTION block_rooms(block UUID, statuses TEXT[]) RETURNS INTEGER
    LANGUAGE sql STABLE
    AS $$ SELECT (SELECT COALESCE(sum(l.quantity), 0) FROM quote_lines l
                  JOIN quotes q ON q.id = l.quote_id
                  WHERE l.room_block_id = block AND q.status <> 'accepted' AND q.status = ANY(statuses))
               + CASE WHEN 'accepted' = ANY(statuses) THEN
                   (SELECT COALESCE(sum(l.quantity), 0) FROM quote_lines l
                    JOIN quotes q ON q.id = l.quote_id
                    WHERE l.room_block_id = block AND q.status = 'accepted'
                      AND NOT EXISTS (SELECT 1 FROM bookings bk WHERE bk.quote_id = q.id))
                 + (SELECT COALESCE(sum(br.rooms), 0) FROM booking_rooms br
                    JOIN bookings bk ON bk.id = br.booking_id
                    WHERE br.room_block_id = block AND bk.status <> 'cancelled')
                 ELSE 0 END $$;

-- ---------------------------------------------------------------------------
-- Hotels
-- ---------------------------------------------------------------------------
ALTER TABLE hotels
    ADD COLUMN state TEXT CHECK (length(state) BETWEEN 1 AND 100),
    ADD COLUMN postal_code TEXT CHECK (length(postal_code) BETWEEN 1 AND 20),
    ADD COLUMN is_demo BOOLEAN NOT NULL DEFAULT FALSE;

-- ---------------------------------------------------------------------------
-- Staff accounts
-- ---------------------------------------------------------------------------
ALTER TABLE users
    ADD COLUMN username TEXT CHECK (username ~ '^[a-z0-9][a-z0-9._-]{2,39}$'),
    ADD COLUMN job_title TEXT CHECK (length(job_title) BETWEEN 1 AND 100),
    ADD COLUMN must_change_password BOOLEAN NOT NULL DEFAULT FALSE;
CREATE UNIQUE INDEX users_username_uk ON users (username) WHERE username IS NOT NULL;

INSERT INTO departments (code, name_en, name_ar) VALUES
    ('sales_support',  'Sales Support',  'دعم المبيعات'),
    ('booking',        'Booking',        'الحجوزات'),
    ('back_office',    'Back Office',    'المكتب الخلفي'),
    ('administration', 'Administration', 'الشؤون الإدارية')
ON CONFLICT (code) DO NOTHING;

-- ---------------------------------------------------------------------------
-- Permissions: one action per key
-- ---------------------------------------------------------------------------
ALTER TABLE permissions ADD COLUMN action TEXT;

INSERT INTO permissions (key, module, description) VALUES
    ('users.create',     'admin',    'Add staff accounts'),
    ('users.delete',     'admin',    'Deactivate and reactivate staff accounts'),
    ('roles.manage',     'admin',    'Create, change and remove roles and give extra permissions'),
    ('events.create',    'events',   'Create events'),
    ('leads.create',     'leads',    'Create and import leads'),
    ('hotels.create',    'hotels',   'Add hotels and room blocks'),
    ('crm.create',       'crm',      'Add companies and contacts'),
    ('pipeline.create',  'pipeline', 'Create opportunities'),
    ('packages.create',  'packages', 'Create quotes'),
    ('bookings.create',  'bookings', 'Create a booking from an accepted, paid quote'),
    ('bookings.approve', 'bookings', 'Process bookings: start, confirm, complete and reopen'),
    ('bookings.assign',  'bookings', 'Assign bookings to a booking agent'),
    ('bookings.delete',  'bookings', 'Cancel bookings');

-- Modules as the screens name them.
UPDATE permissions SET module = split_part(key, '.', 1);

UPDATE permissions SET description = d.description FROM (VALUES
    ('users.manage',   'Edit staff accounts, their roles and passwords'),
    ('events.write',   'Edit events'),
    ('leads.write',    'Edit leads'),
    ('hotels.write',   'Edit hotels, contracts and room blocks'),
    ('crm.write',      'Edit companies and contacts, log activities'),
    ('pipeline.write', 'Edit opportunities'),
    ('packages.write', 'Edit quotes and send them'),
    ('bookings.write', 'Edit bookings: payment, rooms, guests and notes')
) AS d(key, description) WHERE permissions.key = d.key;

UPDATE permissions SET action = CASE
    WHEN key LIKE '%.read' THEN 'view'
    WHEN key LIKE '%.create' THEN 'create'
    WHEN key LIKE '%.delete' THEN 'delete'
    WHEN key LIKE '%.approve' THEN 'approve'
    WHEN key LIKE '%.assign' THEN 'assign'
    ELSE 'edit' END;
ALTER TABLE permissions
    ALTER COLUMN action SET NOT NULL,
    ADD CONSTRAINT permissions_action_check
        CHECK (action IN ('view', 'create', 'edit', 'delete', 'approve', 'assign'));

-- Nobody loses what they could do: creating used to be part of '.write' or 'users.manage'.
INSERT INTO role_permissions (role_id, permission_key, scope)
SELECT rp.role_id, m.new_key, rp.scope
FROM role_permissions rp
JOIN (VALUES
    ('events.write',   'events.create'),
    ('leads.write',    'leads.create'),
    ('hotels.write',   'hotels.create'),
    ('crm.write',      'crm.create'),
    ('pipeline.write', 'pipeline.create'),
    ('packages.write', 'packages.create'),
    ('users.manage',   'users.create'),
    ('users.manage',   'users.delete'),
    ('bookings.write', 'bookings.approve'),
    ('bookings.write', 'bookings.assign'),
    ('bookings.write', 'bookings.delete')
) AS m(old_key, new_key) ON m.old_key = rp.permission_key
ON CONFLICT DO NOTHING;

-- Sales creates and manages the bookings of their own deals.
INSERT INTO role_permissions (role_id, permission_key, scope)
SELECT r.id, m.perm, m.scope
FROM (VALUES
    ('sales_executive', 'bookings.create', 1), ('sales_executive', 'bookings.write', 1),
    ('sales_manager', 'bookings.create', 2), ('sales_manager', 'bookings.write', 2),
    ('department_manager', 'bookings.create', 3)
) AS m(role_code, perm, scope)
JOIN roles r ON r.code = m.role_code
ON CONFLICT DO NOTHING;

-- ---------------------------------------------------------------------------
-- Roles: editable, and the departments' own roles
-- ---------------------------------------------------------------------------
ALTER TABLE roles ADD COLUMN updated_at TIMESTAMPTZ NOT NULL DEFAULT now();

INSERT INTO roles (code, name, description, is_system) VALUES
    ('sales_support', 'Sales Support', 'Reviews new leads and hands them to the sales team', TRUE),
    ('booking_agent', 'Booking Agent', 'Processes bookings Sales created: hotel confirmations and rooming lists', TRUE),
    ('back_office',   'Back Office',   'Handles payments and paperwork after a booking',     TRUE),
    ('administrator', 'Administrator', 'Manages employees, roles, permissions and settings', TRUE)
ON CONFLICT (code) DO NOTHING;

INSERT INTO role_permissions (role_id, permission_key, scope)
SELECT r.id, m.perm, m.scope
FROM (VALUES
    ('sales_support', 'events.read', 4), ('sales_support', 'leads.read', 4),
    ('sales_support', 'leads.create', 4), ('sales_support', 'leads.write', 4),
    ('sales_support', 'leads.assign', 4), ('sales_support', 'crm.read', 4),
    ('sales_support', 'pipeline.read', 4), ('sales_support', 'hotels.read', 4),

    ('booking_agent', 'events.read', 4), ('booking_agent', 'hotels.read', 4),
    ('booking_agent', 'crm.read', 4), ('booking_agent', 'pipeline.read', 4),
    ('booking_agent', 'packages.read', 4), ('booking_agent', 'bookings.read', 4),
    ('booking_agent', 'bookings.write', 4), ('booking_agent', 'bookings.approve', 4),
    ('booking_agent', 'bookings.assign', 4), ('booking_agent', 'bookings.delete', 4),

    ('back_office', 'events.read', 4), ('back_office', 'hotels.read', 4),
    ('back_office', 'crm.read', 4), ('back_office', 'packages.read', 4),
    ('back_office', 'bookings.read', 4), ('back_office', 'bookings.write', 4),
    ('back_office', 'finance.read', 4), ('back_office', 'finance.write', 4),

    ('administrator', 'users.read', 4), ('administrator', 'users.create', 4),
    ('administrator', 'users.manage', 4), ('administrator', 'users.delete', 4),
    ('administrator', 'roles.read', 4), ('administrator', 'roles.manage', 4),
    ('administrator', 'audit.read', 4)
) AS m(role_code, perm, scope)
JOIN roles r ON r.code = m.role_code
ON CONFLICT DO NOTHING;

-- The owner keeps every permission, including the new ones.
INSERT INTO role_permissions (role_id, permission_key, scope)
SELECT r.id, p.key, 4 FROM roles r CROSS JOIN permissions p WHERE r.code = 'owner'
ON CONFLICT DO NOTHING;

-- Extra access for one employee, on top of their roles. Reach adds up the same way.
CREATE TABLE user_permissions (
    user_id         UUID NOT NULL REFERENCES users(id) ON DELETE CASCADE,
    permission_key  TEXT NOT NULL REFERENCES permissions(key) ON DELETE CASCADE,
    scope           SMALLINT NOT NULL CHECK (scope BETWEEN 1 AND 4),
    granted_by      UUID REFERENCES users(id),
    created_at      TIMESTAMPTZ NOT NULL DEFAULT now(),
    PRIMARY KEY (user_id, permission_key)
);

-- Whether a person holds a permission through any role or an extra grant, at any reach.
CREATE FUNCTION user_has_permission(uid UUID, perm TEXT) RETURNS BOOLEAN
    LANGUAGE sql STABLE
    AS $$ SELECT EXISTS (SELECT 1 FROM user_roles ur JOIN role_permissions rp ON rp.role_id = ur.role_id
                         WHERE ur.user_id = uid AND rp.permission_key = perm)
              OR EXISTS (SELECT 1 FROM user_permissions up WHERE up.user_id = uid AND up.permission_key = perm) $$;
