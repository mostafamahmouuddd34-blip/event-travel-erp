#!/usr/bin/env bash
# End-to-end checks against a running erp-server with a freshly migrated database
# that holds one owner account. Usage:
#   BASE_URL=http://localhost:8080 OWNER_EMAIL=... OWNER_PASSWORD=... tools/api_smoke_test.sh
set -euo pipefail

BASE_URL="${BASE_URL:-http://localhost:8080}"
OWNER_EMAIL="${OWNER_EMAIL:?set OWNER_EMAIL}"
OWNER_PASSWORD="${OWNER_PASSWORD:?set OWNER_PASSWORD}"
RUN_ID="$(date +%s)$RANDOM"
failures=0

# call METHOD PATH [TOKEN] [JSON] -> sets $STATUS and $BODY
call() {
    local method="$1" path="$2" token="${3:-}" data="${4:-}"
    local args=(-s -o /tmp/erp_smoke_body -w '%{http_code}' -X "$method" "$BASE_URL$path"
                -H 'content-type: application/json')
    [[ -n "$token" ]] && args+=(-H "authorization: Bearer $token")
    [[ -n "$data" ]] && args+=(--data "$data")
    STATUS="$(curl "${args[@]}")"
    BODY="$(cat /tmp/erp_smoke_body)"
}

expect() {
    local name="$1" want="$2"
    if [[ "$STATUS" == "$want" ]]; then
        echo "ok    $name"
    else
        echo "FAIL  $name: expected $want, got $STATUS: $BODY"
        failures=$((failures + 1))
    fi
}

check() {
    local name="$1" expr="$2"
    if jq -e "$expr" <<<"$BODY" >/dev/null; then
        echo "ok    $name"
    else
        echo "FAIL  $name: $expr not true for $BODY"
        failures=$((failures + 1))
    fi
}

login() {
    call POST /api/v1/auth/login "" "{\"email\":\"$1\",\"password\":\"$2\"}"
    jq -r '.token // empty' <<<"$BODY"
}

call GET /api/v1/health;                       expect "health" 200
call GET /api/v1/users;                        expect "users need sign-in" 401
call GET /api/v1/nope;                         expect "unknown endpoint is JSON 404" 404
check "404 body is JSON" '.error.code == "not_found"'
call POST /api/v1/auth/login "" '{"email":"x"}'; expect "login validates body" 400
call POST /api/v1/auth/login "" "{\"email\":\"$OWNER_EMAIL\",\"password\":\"wrong-password\"}"
expect "wrong password" 401
call POST /api/v1/auth/login "" '{"email":"nobody@example.com","password":"whatever-long"}'
expect "unknown email looks the same" 401
check "same error code" '.error.code == "invalid_credentials"'

OWNER="$(login "$OWNER_EMAIL" "$OWNER_PASSWORD")"
[[ -n "$OWNER" ]] && echo "ok    owner login" || { echo "FAIL  owner login: $BODY"; exit 1; }

call GET /api/v1/auth/me "$OWNER";             expect "me" 200
check "owner has users.manage on all" '.permissions["users.manage"] == "all"'
call GET /api/v1/roles "$OWNER";               expect "roles" 200
check "15 built-in roles" '([.data[] | select(.is_system)] | length) == 15'
check "sales executive sees own leads only" \
      '(.data[] | select(.code == "sales_executive") | .permissions["leads.read"]) == "own"'
call GET /api/v1/departments "$OWNER";         expect "departments" 200
check "Arabic names present" '.data[0].name.ar | length > 0'

MGR_EMAIL="manager.$RUN_ID@agency.test"
EXE_EMAIL="exec.$RUN_ID@agency.test"
PW="initial-password-1"
call POST /api/v1/users "$OWNER" "{\"email\":\"$MGR_EMAIL\",\"full_name\":\"Sales Manager\",\"password\":\"$PW\",\"department\":\"sales\",\"roles\":[\"sales_manager\"]}"
expect "create sales manager" 201
MGR_ID="$(jq -r .id <<<"$BODY")"
call POST /api/v1/users "$OWNER" "{\"email\":\"$EXE_EMAIL\",\"full_name\":\"سارة أحمد\",\"password\":\"$PW\",\"department\":\"sales\",\"manager_id\":\"$MGR_ID\",\"locale\":\"ar\",\"roles\":[\"sales_executive\"]}"
expect "create sales executive (Arabic name)" 201
EXE_ID="$(jq -r .id <<<"$BODY")"
check "Arabic name stored intact" '.full_name == "سارة أحمد"'
call POST /api/v1/users "$OWNER" "{\"email\":\"$EXE_EMAIL\",\"full_name\":\"Dup\",\"password\":\"$PW\"}"
expect "duplicate email" 409
call POST /api/v1/users "$OWNER" '{"email":"bad","full_name":"X","password":"initial-password-1"}'
expect "invalid email" 400
call POST /api/v1/users "$OWNER" "{\"email\":\"r$RUN_ID@agency.test\",\"full_name\":\"X\",\"password\":\"$PW\",\"roles\":[\"no_such_role\"]}"
expect "unknown role" 400
call POST /api/v1/users "$OWNER" "{\"email\":\"s$RUN_ID@agency.test\",\"full_name\":\"X\",\"password\":\"short\"}"
expect "weak password" 400

MGR="$(login "$MGR_EMAIL" "$PW")"
EXE="$(login "$EXE_EMAIL" "$PW")"
call GET /api/v1/users "$MGR";                 expect "manager lists team" 200
check "manager sees self and report only" '(.data | length) == 2'
call GET /api/v1/users "$EXE";                 expect "executive cannot list users" 403
call GET "/api/v1/users/$MGR_ID" "$MGR";       expect "manager reads self" 200
call GET "/api/v1/users/$(jq -r .user.id <<<"$(curl -s -XPOST "$BASE_URL/api/v1/auth/login" -H 'content-type: application/json' -d "{\"email\":\"$OWNER_EMAIL\",\"password\":\"$OWNER_PASSWORD\"}")")" "$MGR"
expect "manager cannot read owner (out of scope)" 404
call POST /api/v1/users "$MGR" "{\"email\":\"t$RUN_ID@agency.test\",\"full_name\":\"X\",\"password\":\"$PW\"}"
expect "manager cannot create users" 403
call GET /api/v1/audit "$EXE";                 expect "executive cannot read audit" 403

call PATCH "/api/v1/users/$EXE_ID" "$OWNER" '{"full_name":"Sara Ahmed","roles":["sales_executive","operations_agent"]}'
expect "update user" 200
check "roles replaced" '.roles == ["operations_agent","sales_executive"]'
call PATCH "/api/v1/users/$(jq -r .id <<<"$(curl -s "$BASE_URL/api/v1/auth/me" -H "authorization: Bearer $OWNER")")" "$OWNER" '{"is_active":false}'
expect "cannot deactivate self" 400

call POST /api/v1/auth/password "$EXE" "{\"current_password\":\"$PW\",\"new_password\":\"a-brand-new-password\"}"
expect "change own password" 204
call GET /api/v1/auth/me "$EXE";               expect "current session survives password change" 200

call PATCH "/api/v1/users/$EXE_ID" "$OWNER" '{"is_active":false}'
expect "deactivate user" 200
call GET /api/v1/auth/me "$EXE";               expect "deactivated user is signed out" 401
call POST /api/v1/auth/login "" "{\"email\":\"$EXE_EMAIL\",\"password\":\"a-brand-new-password\"}"
expect "deactivated user cannot sign in" 401

for _ in 1 2 3 4 5; do
    call POST /api/v1/auth/login "" "{\"email\":\"$MGR_EMAIL\",\"password\":\"wrong-password\"}"
done
call POST /api/v1/auth/login "" "{\"email\":\"$MGR_EMAIL\",\"password\":\"$PW\"}"
expect "account locks after 5 failures" 423

call GET "/api/v1/audit?entity_type=user&entity_id=$EXE_ID" "$OWNER"
expect "audit trail" 200
check "audit records create, updates and login" \
      '([.data[].action] | index("user.create") != null and index("user.update") != null and index("auth.login") != null)'
check "audit keeps before and after" '([.data[] | select(.action == "user.update")][-1].before.full_name == "سارة أحمد")'
check "audit never stores password hashes" '([.. | objects | has("password_hash")] | any) | not'

call GET /api/v1/dashboard "$OWNER";          expect "owner dashboard" 200
check "owner dashboard has people, roles, security" '.people.scope == "all" and (.roles | length) >= 15 and .security.scope == "all"'
call GET /api/v1/dashboard "$EXE";            expect "deactivated executive cannot load dashboard" 401
call POST /api/v1/users "$OWNER" "{\"email\":\"plain.$RUN_ID@agency.test\",\"full_name\":\"Plain User\",\"password\":\"$PW\",\"roles\":[\"operations_agent\"]}"
expect "create operations agent" 201
PLAIN="$(login "plain.$RUN_ID@agency.test" "$PW")"
call GET /api/v1/dashboard "$PLAIN";          expect "operations agent dashboard" 200
check "no people, roles or security sections without permission" '(has("people") or has("roles") or has("security") or has("recent_activity")) | not'
check "access lists bookings with all scope" '.access.bookings == "all"'
call PATCH /api/v1/auth/me "$PLAIN" '{"locale":"ar","full_name":"مستخدم عادي"}'
expect "update own profile" 200
check "profile saved" '.locale == "ar" and .full_name == "مستخدم عادي"'
call PATCH /api/v1/auth/me "$PLAIN" '{"locale":"fr"}'; expect "unsupported locale rejected" 400

# --- Phase 2: events, leads, CRM, pipeline, activities ---------------------------------------
mkuser() {  # local-part full-name roles-json [manager-id] -> prints id
    local extra=""
    [[ -n "${4:-}" ]] && extra=",\"manager_id\":\"$4\""
    call POST /api/v1/users "$OWNER" "{\"email\":\"$1.$RUN_ID@agency.test\",\"full_name\":\"$2\",\"password\":\"$PW\",\"department\":\"sales\",\"roles\":$3$extra}"
    jq -r .id <<<"$BODY"
}
SM_ID="$(mkuser smgr "Sales Manager $RUN_ID" '["sales_manager"]')"
S1_ID="$(mkuser sexec1 "Sales Exec One" '["sales_executive"]' "$SM_ID")"
S2_ID="$(mkuser sexec2 "Sales Exec Two" '["sales_executive"]' "$SM_ID")"
RS_ID="$(mkuser research "Researcher $RUN_ID" '["researcher"]')"
SM="$(login "smgr.$RUN_ID@agency.test" "$PW")"
S1="$(login "sexec1.$RUN_ID@agency.test" "$PW")"
S2="$(login "sexec2.$RUN_ID@agency.test" "$PW")"
RS="$(login "research.$RUN_ID@agency.test" "$PW")"

call POST /api/v1/events "$RS" "{\"name\":\"Expo $RUN_ID\",\"city\":\"Dubai\",\"country\":\"ae\",\"start_date\":\"2027-01-25\",\"end_date\":\"2027-01-28\"}"
expect "researcher creates event" 201
check "event starts as draft with normalised country" '.status == "draft" and .country == "AE"'
EV_ID="$(jq -r .id <<<"$BODY")"
call PATCH "/api/v1/events/$EV_ID" "$RS" '{"end_date":"2027-01-01"}'; expect "event cannot end before it starts" 400
call GET "/api/v1/events/$EV_ID" "$S1";        expect "sales do not see draft events" 404
call POST "/api/v1/events/$EV_ID/status" "$RS" '{"status":"approved"}'; expect "researcher cannot approve" 403
call POST "/api/v1/events/$EV_ID/status" "$OWNER" '{"status":"approved"}'; expect "owner approves event" 200
call GET "/api/v1/events/$EV_ID" "$S1";        expect "sales see approved events" 200

call POST /api/v1/leads "$RS" "{\"company_name\":\"Lead Co $RUN_ID\",\"contact_name\":\"Anna Weber\",\"contact_email\":\"Anna.$RUN_ID@leadco.test\",\"event_id\":\"$EV_ID\",\"owner_id\":null}"
expect "researcher adds a lead to the pool" 201
check "pool lead is unassigned" '.owner == null and .status == "new"'
LEAD_ID="$(jq -r .id <<<"$BODY")"
call POST /api/v1/leads "$RS" "{\"company_name\":\"LEAD CO $RUN_ID\",\"event_id\":\"$EV_ID\",\"owner_id\":null}"
expect "duplicate lead for the same event" 409
call POST /api/v1/leads "$S1" "{\"company_name\":\"Other $RUN_ID\",\"owner_id\":\"$S2_ID\"}"
expect "sales executive cannot give a lead to someone else" 403
call GET "/api/v1/leads/$LEAD_ID" "$S1";       expect "executive does not see the pool" 404
call GET "/api/v1/assignees?module=leads" "$SM"; expect "manager lists assignees" 200
check "assignees are the manager's team" "([.data[].id] | sort) == ([\"$SM_ID\",\"$S1_ID\",\"$S2_ID\"] | sort)"
call POST "/api/v1/leads/$LEAD_ID/assign" "$SM" "{\"owner_id\":\"$RS_ID\"}"
expect "manager cannot assign outside the team" 400
call POST "/api/v1/leads/$LEAD_ID/assign" "$SM" "{\"owner_id\":\"$S1_ID\"}"
expect "manager assigns the lead" 200
call GET "/api/v1/leads/$LEAD_ID" "$S2";       expect "other executive cannot see it" 404
call PATCH "/api/v1/leads/$LEAD_ID" "$S1" '{"status":"disqualified"}'; expect "disqualify needs a reason" 400
call PATCH "/api/v1/leads/$LEAD_ID" "$S1" '{"status":"converted"}';    expect "converted only through convert" 400
call PATCH "/api/v1/leads/$LEAD_ID" "$S1" '{"status":"qualified"}';    expect "executive qualifies lead" 200
call POST /api/v1/activities "$S1" "{\"entity_type\":\"lead\",\"entity_id\":\"$LEAD_ID\",\"kind\":\"task\",\"subject\":\"Send hotel options\",\"due_at\":\"2026-01-01T09:00:00Z\"}"
expect "add follow-up task" 201
check "task is open and overdue" '.done_at == null and .overdue == true'
TASK_ID="$(jq -r .id <<<"$BODY")"
call PATCH "/api/v1/activities/$TASK_ID" "$S2" '{"done":true}';  expect "colleague cannot close the task" 404
call PATCH "/api/v1/activities/$TASK_ID" "$S1" '{"done":true}';  expect "owner closes the task" 200
check "task done" '.done_at != null'

call POST "/api/v1/leads/$LEAD_ID/convert" "$S1" '{"estimated_value":"48000","rooms":40,"nights":4}'
expect "convert lead" 201
check "conversion creates company, contact and deal" '.lead.status == "converted" and .opportunity.stage == "prospecting" and .opportunity.estimated_value == "48000.00" and .opportunity.contact.full_name == "Anna Weber"'
CO_ID="$(jq -r .company_id <<<"$BODY")"
OPP_ID="$(jq -r .opportunity.id <<<"$BODY")"
call POST "/api/v1/leads/$LEAD_ID/convert" "$S1" '{}'; expect "lead converts only once" 409
call GET "/api/v1/companies/$CO_ID" "$S1";     expect "company detail" 200
check "company has its contact and deal" '(.contacts | length) == 1 and .contacts[0].is_primary and (.opportunities | length) == 1'
call GET "/api/v1/companies/$CO_ID" "$S2";     expect "other executive cannot see the client" 404
call POST /api/v1/companies "$S2" "{\"name\":\"lead co $RUN_ID\"}"; expect "duplicate company" 409
call POST "/api/v1/companies/$CO_ID/contacts" "$S1" "{\"full_name\":\"Jonas Braun\",\"is_primary\":true}"
expect "add contact" 201
call GET "/api/v1/companies/$CO_ID" "$S1"
check "only one primary contact" '([.contacts[] | select(.is_primary)] | length) == 1 and .contacts[0].full_name == "Jonas Braun"'

call PATCH "/api/v1/opportunities/$OPP_ID" "$S1" '{"stage":"lost"}';  expect "lost needs a reason" 400
call PATCH "/api/v1/opportunities/$OPP_ID" "$S1" '{"stage":"won"}';   expect "deal won" 200
check "won deal is closed" '.closed_at != null'
call PATCH "/api/v1/opportunities/$OPP_ID" "$S1" '{"stage":"negotiation"}'; expect "deal reopened" 200
check "reopened deal is open again" '.closed_at == null'
call PATCH "/api/v1/opportunities/$OPP_ID" "$S2" '{"stage":"won"}';   expect "colleague cannot move the deal" 404
call GET /api/v1/pipeline/summary "$SM";       expect "pipeline summary" 200
check "manager sees the team's deal" '.stages.negotiation.count >= 1'
call GET /api/v1/dashboard "$S1";              expect "executive dashboard" 200
check "dashboard has sales sections" 'has("leads") and .pipeline.open_count == 1 and has("tasks") and (.upcoming_events | length) >= 1'
call GET "/api/v1/audit?entity_type=lead&entity_id=$LEAD_ID" "$OWNER"
check "lead history is audited" '([.data[].action] | index("lead.convert") != null and index("lead.assign") != null and index("activity.create") != null)'

# --- Phase 3: hotels, room blocks, pricing, quotes ----------------------------------------
SO_ID="$(mkuser sourcing "Sourcing Officer $RUN_ID" '["sourcing_officer"]')"
PA_ID="$(mkuser pricing "Pricing Analyst $RUN_ID" '["pricing_analyst"]')"
FM_ID="$(mkuser finance "Finance Manager $RUN_ID" '["finance_manager"]')"
SO="$(login "sourcing.$RUN_ID@agency.test" "$PW")"
PA="$(login "pricing.$RUN_ID@agency.test" "$PW")"
FM="$(login "finance.$RUN_ID@agency.test" "$PW")"

call POST /api/v1/hotels "$S1" "{\"name\":\"Harbour View $RUN_ID\",\"city\":\"Dubai\",\"country\":\"AE\"}"
expect "sales cannot add hotels" 403
call POST /api/v1/hotels "$SO" "{\"name\":\"Harbour View $RUN_ID\",\"city\":\"Dubai\",\"country\":\"ae\",\"stars\":4}"
expect "sourcing adds a hotel" 201
check "hotel is active" '.active == true and .country == "AE" and .stars == 4'
HOTEL_ID="$(jq -r .id <<<"$BODY")"
call POST /api/v1/hotels "$SO" "{\"name\":\"HARBOUR VIEW $RUN_ID\",\"city\":\"dubai\",\"country\":\"AE\"}"
expect "duplicate hotel in the same city" 409

call POST /api/v1/events "$RS" "{\"name\":\"Draft Fair $RUN_ID\",\"city\":\"Riyadh\",\"country\":\"SA\",\"start_date\":\"2027-02-10\",\"end_date\":\"2027-02-12\"}"
DRAFT_EV="$(jq -r .id <<<"$BODY")"
BLOCK="{\"hotel_id\":\"$HOTEL_ID\",\"event_id\":\"$EV_ID\",\"room_type\":\"Deluxe double\",\"rooms\":100,\"check_in\":\"2027-01-24\",\"check_out\":\"2027-01-28\",\"net_rate\":\"180\",\"currency\":\"eur\",\"attrition_pct\":20,\"release_date\":\"2026-12-24\",\"status\":\"contracted\",\"breakfast\":true}"
call POST /api/v1/room-blocks "$SO" "${BLOCK/$EV_ID/$DRAFT_EV}"; expect "no blocks for draft events" 400
call POST /api/v1/room-blocks "$SO" "${BLOCK/2027-01-28/2027-01-24}"; expect "check-out after check-in" 400
call POST /api/v1/room-blocks "$SO" "$BLOCK";  expect "sourcing contracts a room block" 201
check "block pickup starts empty" '.nights == 4 and .sold == 0 and .at_risk == 80 and .exposure == "57600.00" and .net_rate == "180.00"'
BLOCK_ID="$(jq -r .id <<<"$BODY")"
call GET "/api/v1/room-blocks/$BLOCK_ID" "$S1"; expect "sales see the block" 200
check "sales see list rate but not cost" '(has("net_rate") | not) and (has("exposure") | not) and .list_rate == "216.00"'

call GET /api/v1/pricing "$S1";                expect "sales read pricing" 200
check "default rule 20/10/5" '.default.markup_pct == "20.00" and .default.floor_pct == "10.00" and .default.discount_limit_pct == "5.00"'
call PUT /api/v1/pricing/fx "$S1" '{"currency":"EUR","usd_rate":"1.1"}'; expect "sales cannot set rates" 403
call PUT /api/v1/pricing/fx "$PA" '{"currency":"USD","usd_rate":"2"}';   expect "the base rate is fixed" 400
call PUT /api/v1/pricing/fx "$PA" '{"currency":"EUR","usd_rate":"0"}';   expect "rate must be positive" 400

call POST /api/v1/quotes "$S1" "{\"opportunity_id\":\"$OPP_ID\",\"currency\":\"USD\"}"
expect "executive starts a quote" 201
check "quote is a draft" '.status == "draft" and (.label | startswith("Q-")) and .total == "0.00" and (has("cost_total") | not)'
Q_ID="$(jq -r .id <<<"$BODY")"
# A made-up currency nobody has a rate for, so this holds on every run.
NO_RATE="X$(tr '0-9' 'A-J' <<<"${RUN_ID: -2}")"
call POST /api/v1/quotes "$S1" "{\"opportunity_id\":\"$OPP_ID\",\"currency\":\"$NO_RATE\"}"
QX_ID="$(jq -r .id <<<"$BODY")"
call POST "/api/v1/quotes/$QX_ID/lines" "$S1" "{\"kind\":\"room\",\"room_block_id\":\"$BLOCK_ID\",\"quantity\":40}"
expect "no exchange rate, no room price" 400
check "error says so" '.error.code == "fx_missing"'
call PUT /api/v1/pricing/fx "$PA" '{"currency":"EUR","usd_rate":"1.1"}'; expect "pricing sets the EUR rate" 200
call POST "/api/v1/quotes/$Q_ID/lines" "$S1" "{\"kind\":\"room\",\"room_block_id\":\"$BLOCK_ID\",\"quantity\":101}"
expect "not more rooms than the block" 409
call POST "/api/v1/quotes/$Q_ID/lines" "$S1" "{\"kind\":\"room\",\"room_block_id\":\"$BLOCK_ID\",\"quantity\":40}"
expect "add 40 rooms" 201
check "rooms priced from cost plus markup" '.lines[0].unit_price == "237.60" and .lines[0].nights == 4 and .lines[0].line_total == "38016.00" and (.lines[0] | has("unit_cost") | not)'
call POST "/api/v1/quotes/$Q_ID/lines" "$S1" '{"kind":"transfer","description":"Airport transfer","quantity":2,"unit_price":"80"}'
expect "a service needs its cost" 400
call POST "/api/v1/quotes/$Q_ID/lines" "$S1" '{"kind":"transfer","description":"Airport transfer","quantity":2,"unit_price":"80","unit_cost":"50"}'
expect "add transfers" 201
check "subtotal adds up" '.subtotal == "38176.00" and .total == "38176.00" and .margin_band == "healthy"'
call GET "/api/v1/quotes/$Q_ID" "$S2";         expect "colleague cannot see the quote" 404
call GET "/api/v1/quotes/$Q_ID" "$FM";         expect "finance sees the quote" 200
check "finance sees cost and margin" '.cost_total == "31780.00" and .margin == "6396.00" and .margin_pct == "16.75"'

call PATCH "/api/v1/quotes/$Q_ID" "$S1" '{"discount_pct":"8"}'; expect "give 8% off" 200
check "discount applied" '.discount_total == "3054.08" and .total == "35121.92" and .margin_band == "below_floor"'
call POST "/api/v1/quotes/$Q_ID/send" "$S1";   expect "a draft cannot be sent" 409
call POST "/api/v1/quotes/$Q_ID/submit" "$S1"; expect "submit" 200
check "held for both approvals" '.status == "pending_approval" and .needs_discount_approval and .needs_floor_approval'
call PATCH "/api/v1/quotes/$Q_ID" "$S1" '{"notes":"x"}'; expect "submitted quote is locked" 409
call POST "/api/v1/quotes/$Q_ID/approve" "$S1"; expect "no approving your own quote" 403
call POST "/api/v1/quotes/$Q_ID/approve" "$S2"; expect "colleague cannot approve" 404
call POST "/api/v1/quotes/$Q_ID/approve" "$SM"; expect "manager approves the discount" 200
check "still waiting for finance" '.status == "pending_approval" and .discount_approved_by.id != null and .floor_approved_by == null and .can_approve == false'
call POST "/api/v1/quotes/$Q_ID/approve" "$SM"; expect "manager cannot approve the margin" 403
call GET "/api/v1/quotes?status=pending_approval" "$FM"
check "finance sees it waiting" "[.data[] | select(.id == \"$Q_ID\") | .can_approve] == [true]"
call GET /api/v1/dashboard "$FM"
check "finance dashboard counts it" '.quotes.waiting_for_me >= 1'
call GET /api/v1/dashboard "$SM"
check "manager has nothing left to approve on it" '.quotes.pending >= 1'
call POST "/api/v1/quotes/$Q_ID/approve" "$FM"; expect "finance approves the margin" 200
check "quote approved" '.status == "approved"'
call POST "/api/v1/quotes/$Q_ID/send" "$S1";   expect "send to client" 200
check "sent" '.status == "sent" and .sent_at != null'
call POST "/api/v1/quotes/$Q_ID/decline" "$S1" '{}'; expect "decline needs a reason" 400
call POST "/api/v1/quotes/$Q_ID/revise" "$S1"; expect "revise a sent quote" 201
check "new version is a draft copy" '.version == 2 and .status == "draft" and (.lines | length) == 2 and .total == "35121.92"'
Q2_ID="$(jq -r .id <<<"$BODY")"
call GET "/api/v1/quotes/$Q_ID" "$S1"
check "old version superseded" '.status == "superseded"'
call PATCH "/api/v1/quotes/$Q2_ID" "$S1" '{"discount_pct":"5"}'; expect "lower the discount" 200
call POST "/api/v1/quotes/$Q2_ID/submit" "$S1"; expect "resubmit" 200
check "within the rules: approved at once" '.status == "approved" and (.needs_discount_approval | not) and (.needs_floor_approval | not)'
call POST "/api/v1/quotes/$Q2_ID/send" "$S1";  expect "send version 2" 200
call POST "/api/v1/quotes/$Q2_ID/accept" "$S1"; expect "client accepts" 200
check "accepted" '.status == "accepted" and .decided_at != null'
call GET "/api/v1/opportunities/$OPP_ID" "$S1"
check "deal won at the quote total" '.stage == "won" and .estimated_value == "36267.20" and .currency == "USD"'
call GET "/api/v1/room-blocks/$BLOCK_ID" "$SO"
check "rooms sold and exposure down" '.sold == 40 and .available == 60 and .at_risk == 40 and .exposure == "28800.00"'
call PATCH "/api/v1/room-blocks/$BLOCK_ID" "$SO" '{"rooms":30}';      expect "cannot cut below rooms sold" 409
call PATCH "/api/v1/room-blocks/$BLOCK_ID" "$SO" '{"currency":"USD"}'; expect "block in use keeps its currency" 409
call PATCH "/api/v1/room-blocks/$BLOCK_ID" "$SO" '{"rooms":120}';     expect "add rooms to the block" 200
call POST /api/v1/quotes "$S1" "{\"opportunity_id\":\"$OPP_ID\"}";    expect "no new quotes on a won deal" 409
call POST "/api/v1/quotes/$Q2_ID/revise" "$S1"; expect "accepted quote cannot be revised" 409

call PUT /api/v1/pricing/rules "$S1" "{\"event_id\":\"$EV_ID\",\"markup_pct\":\"25\",\"floor_pct\":\"12\",\"discount_limit_pct\":\"3\"}"
expect "sales cannot change rules" 403
call PUT /api/v1/pricing/rules "$PA" '{"markup_pct":"25","floor_pct":"100","discount_limit_pct":"3"}'
expect "floor must stay below 100%" 400
call PUT /api/v1/pricing/rules "$PA" "{\"event_id\":\"$EV_ID\",\"markup_pct\":\"25\",\"floor_pct\":\"12\",\"discount_limit_pct\":\"3\"}"
expect "pricing sets an event rule" 200
check "event rule listed" "[.events[] | select(.event.id == \"$EV_ID\") | .markup_pct] == [\"25.00\"]"
call GET "/api/v1/room-blocks/$BLOCK_ID" "$S1"
check "list rate follows the event rule" '.list_rate == "225.00"'
call DELETE "/api/v1/pricing/rules/$EV_ID" "$PA"; expect "remove the event rule" 200
call GET "/api/v1/quotes?opportunity_id=$OPP_ID" "$SM"; expect "manager lists the deal's quotes" 200
check "all three quotes listed, the others superseded" '(.data | length) == 3 and ([.data[] | select(.status == "accepted")] | length) == 1'
call GET /api/v1/dashboard "$SO"
check "sourcing dashboard shows inventory and exposure" '.inventory.rooms >= 120 and .inventory.sold >= 40 and (.inventory.exposure_totals | has("EUR"))'
call GET /api/v1/dashboard "$S1"
check "sales dashboard hides exposure" '(.inventory | has("exposure_totals") | not) and .quotes.accepted_this_month >= 1'
call GET "/api/v1/audit?entity_type=quote&entity_id=$Q_ID" "$OWNER"
check "approvals are audited" '([.data[].action] | index("quote.approve_partial") != null and index("quote.approve") != null and index("quote.submit") != null)'

# --- Phase 4: bookings, rooming lists ----------------------------------------------------
OPS_ID="$(mkuser ops "Ops Agent $RUN_ID" '["operations_agent"]')"
OPS="$(login "ops.$RUN_ID@agency.test" "$PW")"
call GET "/api/v1/quotes/$Q2_ID" "$S1"
check "an accepted quote waits for Sales to book it" '.booking_id == null'
call GET /api/v1/dashboard "$S1"
check "sales dashboard counts deals to book" '.bookings.awaiting_booking >= 1'
call POST /api/v1/bookings "$S1" "{\"quote_id\":\"$Q2_ID\",\"payment_status\":\"unpaid\"}"
expect "no booking before the client pays" 409
check "payment is required" '.error.code == "payment_required"'
call POST /api/v1/bookings "$S2" "{\"quote_id\":\"$Q2_ID\",\"payment_status\":\"paid\",\"amount_paid\":\"100\"}"
expect "a colleague cannot book someone else's deal" 404
call POST /api/v1/bookings "$OPS" "{\"quote_id\":\"$Q2_ID\",\"payment_status\":\"paid\",\"amount_paid\":\"100\"}"
expect "operations do not create bookings" 403
call POST /api/v1/bookings "$S1" "{\"quote_id\":\"$Q2_ID\",\"payment_status\":\"deposit\",\"amount_paid\":\"5000\",\"guests_expected\":45,\"special_requests\":\"Late check-out for the team lead\"}"
expect "Sales creates the booking once the client has paid a deposit" 201
BK_ID="$(jq -r .id <<<"$BODY")"
check "booking holds the quoted rooms" '.status == "pending" and .payment_status == "deposit" and .amount_paid == "5000.00" and .guests_expected == 45 and (.label | startswith("B-")) and .rooms_total == 40 and .rooms_confirmed == 0 and (.rooms | length) == 1 and .rooming_due == "2026-12-24" and .is_demo == false'
ROOM_ID="$(jq -r '.rooms[0].id' <<<"$BODY")"
call POST /api/v1/bookings "$S1" "{\"quote_id\":\"$Q2_ID\",\"payment_status\":\"paid\",\"amount_paid\":\"100\"}"
expect "one booking per quote" 409
call GET "/api/v1/quotes/$Q2_ID" "$S1"
check "the quote links its booking" ".booking_id == \"$BK_ID\""
call GET "/api/v1/room-blocks/$BLOCK_ID" "$SO"
check "the rooms stay sold" '.sold == 40'
call GET "/api/v1/bookings/$BK_ID" "$S2";      expect "colleague cannot see it" 404
call PATCH "/api/v1/bookings/$BK_ID" "$S1" '{"payment_status":"paid","amount_paid":"12000"}'; expect "Sales records the full payment" 200
check "payment updated" '.payment_status == "paid" and .amount_paid == "12000.00"'
call PATCH "/api/v1/bookings/$BK_ID" "$S1" '{"payment_status":"maybe"}'; expect "unknown payment status" 400
call POST "/api/v1/bookings/$BK_ID/start" "$S1"; expect "Sales does not process bookings" 403
call POST "/api/v1/bookings/$BK_ID/confirm" "$OPS"; expect "a pending booking is started first" 409
call GET "/api/v1/bookings?q=Sales+Exec" "$OPS"; expect "operations list bookings" 200
call GET "/api/v1/assignees?module=bookings" "$OPS"; expect "operations staff to hand bookings to" 200
check "the agent is listed" "[.data[].id] | index(\"$OPS_ID\") != null"
call POST "/api/v1/bookings/$BK_ID/start" "$OPS"; expect "the booking team starts processing" 200
check "processing, run by whoever started it" ".status == \"processing\" and .started_at != null and .assignee.id == \"$OPS_ID\""
call PATCH "/api/v1/bookings/$BK_ID" "$OPS" "{\"assignee_id\":\"$OPS_ID\"}"; expect "operations take the booking" 200
check "assigned" ".assignee.id == \"$OPS_ID\""
call PATCH "/api/v1/bookings/$BK_ID" "$OPS" "{\"assignee_id\":\"$S1_ID\"}"; expect "only operations staff can be assigned" 400
call GET "/api/v1/bookings?assignee=me" "$OPS"
check "my bookings" "[.data[].id] | index(\"$BK_ID\") != null"
call POST "/api/v1/bookings/$BK_ID/confirm" "$OPS"; expect "cannot confirm before the hotel does" 409
check "says why" '.error.code == "rooms_unconfirmed"'
call PATCH "/api/v1/bookings/$BK_ID/rooms/$ROOM_ID" "$OPS" '{"confirmation_no":"HV-55120"}'
expect "record the hotel's confirmation" 200
check "rooms confirmed" '.rooms_confirmed == 40 and .rooms[0].confirmed_at != null'
call POST "/api/v1/bookings/$BK_ID/confirm" "$OPS"; expect "cannot confirm without names" 409
check "names missing" '.error.code == "names_missing"'
call POST "/api/v1/bookings/$BK_ID/guests/import" "$OPS" '{"text":"Name\tEmail\tPhone\tNationality\nOmar Farouk\tomar@example.com\t+20 100 555 0101\teg\n\"Kamal, Nadia\",nadia@example.com\nعمر خالد\n"}'
expect "paste a rooming list" 201
check "three guests waiting for rooms" '.guest_count == 3 and .unassigned_count == 3 and ([.guests[].full_name] | index("Kamal, Nadia") != null)'
call POST "/api/v1/bookings/$BK_ID/guests/import" "$OPS" '{"text":"Good Name\nBad Email,not-an-email\n"}'
expect "a bad line stops the paste" 400
check "names the line" '.error.code == "invalid_row" and (.error.message | startswith("Line 2"))'
call GET "/api/v1/bookings/$BK_ID" "$OPS"
check "nothing saved from it" '.guest_count == 3'
call POST "/api/v1/bookings/$BK_ID/assign" "$OPS"; expect "seat the guests" 200
check "two to a room" '.unassigned_count == 0 and .rooms_named == 2 and ([.guests[].room_no] | sort) == [1,1,2]'
call POST "/api/v1/bookings/$BK_ID/guests" "$OPS" "{\"full_name\":\"Extra Person\",\"booking_room_id\":\"$ROOM_ID\",\"room_no\":1}"
expect "room 1 is full" 409
call POST "/api/v1/bookings/$BK_ID/guests" "$OPS" "{\"full_name\":\"Early Bird\",\"booking_room_id\":\"$ROOM_ID\",\"arrival\":\"2027-01-20\"}"
expect "stay outside the hotel dates" 400
call POST "/api/v1/bookings/$BK_ID/guests" "$OPS" "{\"full_name\":\"Late Arrival\",\"phone\":\"+971 50 555 0100\",\"booking_room_id\":\"$ROOM_ID\",\"room_no\":3,\"arrival\":\"2027-01-25\"}"
expect "add a guest to room 3" 201
check "four guests in three rooms" '.guest_count == 4 and .rooms_named == 3'
call PATCH "/api/v1/bookings/$BK_ID/rooms/$ROOM_ID" "$OPS" '{"occupancy":1}'; expect "room 1 has two guests" 409
call PATCH "/api/v1/bookings/$BK_ID/rooms/$ROOM_ID" "$OPS" '{"rooms":2}';     expect "room 3 is in use" 409
check "says so" '.error.code == "rooms_in_use"'
call PATCH "/api/v1/bookings/$BK_ID/rooms/$ROOM_ID" "$OPS" '{"rooms":200}';   expect "not more than the block has" 409
call PATCH "/api/v1/bookings/$BK_ID/rooms/$ROOM_ID" "$OPS" '{"rooms":3}';     expect "give 37 rooms back" 200
call GET "/api/v1/room-blocks/$BLOCK_ID" "$SO"
check "the block gets them back" '.sold == 3 and .available == 117'
call POST "/api/v1/bookings/$BK_ID/confirm" "$OPS"; expect "confirm the booking" 200
check "confirmed" '.status == "confirmed" and .confirmed_at != null'
call GET "/api/v1/bookings/$BK_ID/rooming-list.csv" "$OPS"; expect "rooming list for the hotel" 200
if [[ "$(grep -c $'\r$' <<<"$BODY")" == "5" ]] && grep -q "Hotel,Room type,Room,Guest" <<<"$BODY" \
   && grep -q '"Kamal, Nadia"' <<<"$BODY" && grep -q "'+971 50 555 0100" <<<"$BODY" && grep -q "HV-55120" <<<"$BODY"; then
    echo "ok    CSV has a header, quoted names, safe phone numbers and the confirmation"
else
    echo "FAIL  rooming list CSV: $BODY"; failures=$((failures + 1))
fi
LATE_ID="$(curl -s "$BASE_URL/api/v1/bookings/$BK_ID" -H "authorization: Bearer $OPS" | jq -r '.guests[] | select(.full_name == "Late Arrival") | .id')"
call DELETE "/api/v1/bookings/$BK_ID/guests/$LATE_ID" "$OPS"; expect "remove the guest in room 3" 200
check "an unnamed room reopens the booking" '.status == "processing" and .rooms_named == 2'
call PATCH "/api/v1/bookings/$BK_ID/rooms/$ROOM_ID" "$OPS" '{"rooms":2}'; expect "give the empty room back" 200
call POST "/api/v1/bookings/$BK_ID/confirm" "$OPS"; expect "confirm again" 200
call POST "/api/v1/bookings/$BK_ID/complete" "$OPS"; expect "not completed before check-out" 409
call GET /api/v1/dashboard "$OPS"
check "operations dashboard counts bookings" '.bookings.confirmed >= 1 and (.bookings | has("rooming_due"))'
call POST "/api/v1/bookings/$BK_ID/cancel" "$OPS" '{}'; expect "cancelling needs a reason" 400
call POST "/api/v1/bookings/$BK_ID/cancel" "$OPS" '{"reason":"Client cancelled the trip"}'; expect "cancel the booking" 200
check "cancelled" '.status == "cancelled" and .cancel_reason == "Client cancelled the trip"'
call GET "/api/v1/room-blocks/$BLOCK_ID" "$SO"
check "cancelled rooms go back to the block" '.sold == 0 and .available == 120'
call PATCH "/api/v1/bookings/$BK_ID" "$OPS" '{"notes":"x"}'; expect "a cancelled booking is locked" 409
call GET "/api/v1/audit?entity_type=booking&entity_id=$BK_ID" "$OWNER"
check "booking work is audited" '([.data[].action] | index("booking.create") != null and index("booking.start") != null and index("booking.confirm") != null and index("booking.cancel") != null and index("booking.guest_import") != null)'

# --- Phase 5: staff accounts, editable roles, extra permissions, hotels ------------------
call GET /api/v1/permissions "$OWNER";        expect "permission list" 200
check "every permission says its action" '(.data | length) >= 40 and ([.data[].action] | unique) == ["approve","assign","create","delete","edit","view"]'
call GET /api/v1/departments "$OWNER"
check "the agency's departments" '([.data[].code] | index("sales_support") != null and index("booking") != null and index("back_office") != null and index("administration") != null)'

ADM_EMAIL="admin.$RUN_ID@agency.test"
call POST /api/v1/users "$OWNER" "{\"email\":\"$ADM_EMAIL\",\"username\":\"Admin.$RUN_ID\",\"job_title\":\"Office Administrator\",\"full_name\":\"Office Admin\",\"password\":\"$PW\",\"department\":\"administration\",\"roles\":[\"administrator\"]}"
expect "create an administrator with a username and job title" 201
ADM_ID="$(jq -r .id <<<"$BODY")"
check "username lower-cased, job title kept" ".username == \"admin.$RUN_ID\" and .job_title == \"Office Administrator\" and .department == \"administration\""
call POST /api/v1/users "$OWNER" "{\"email\":\"dupname.$RUN_ID@agency.test\",\"username\":\"admin.$RUN_ID\",\"full_name\":\"X\",\"password\":\"$PW\"}"
expect "usernames are unique" 409
call POST /api/v1/users "$OWNER" "{\"email\":\"badname.$RUN_ID@agency.test\",\"username\":\"a@b\",\"full_name\":\"X\",\"password\":\"$PW\"}"
expect "a username cannot look like an email" 400
ADM="$(login "admin.$RUN_ID" "$PW")"
[[ -n "$ADM" ]] && echo "ok    sign in with a username" || { echo "FAIL  username sign-in: $BODY"; failures=$((failures + 1)); }

call POST /api/v1/roles "$ADM" "{\"name\":\"Visa Desk $RUN_ID\",\"description\":\"Handles visa letters\",\"permissions\":{\"bookings.read\":\"all\",\"bookings.write\":\"all\",\"crm.read\":\"all\"}}"
expect "administrator creates a role" 201
check "code made from the name" '(.code | startswith("visa_desk")) and .is_system == false and .permissions["bookings.write"] == "all"'
VISA_ROLE="$(jq -r .code <<<"$BODY")"
call POST /api/v1/roles "$ADM" "{\"name\":\"visa desk $RUN_ID\"}"; expect "role names are unique" 409
call POST /api/v1/roles "$ADM" '{"name":"Broken","permissions":{"bookings.read":"everything"}}'; expect "a reach must be own, team, department or all" 400
call POST /api/v1/roles "$ADM" '{"name":"Ghost","permissions":{"ghost.read":"all"}}'; expect "unknown permissions are refused" 400
call PATCH "/api/v1/roles/$VISA_ROLE" "$ADM" '{"permissions":{"bookings.read":"all","crm.read":"all"}}'; expect "change what a role allows" 200
check "permission removed" '.permissions | has("bookings.write") | not'
call PATCH /api/v1/roles/owner "$ADM" '{"name":"Boss"}'; expect "the Owner role is fixed" 403
call POST /api/v1/roles "$S1" '{"name":"Sneaky"}'; expect "sales cannot create roles" 403

VISA_EMAIL="visa.$RUN_ID@agency.test"
call POST /api/v1/users "$ADM" "{\"email\":\"$VISA_EMAIL\",\"full_name\":\"Visa Clerk\",\"password\":\"$PW\",\"department\":\"back_office\",\"roles\":[\"$VISA_ROLE\"],\"extra_permissions\":{\"hotels.read\":\"all\"}}"
expect "administrator adds an employee with a custom role and an extra permission" 201
VISA_ID="$(jq -r .id <<<"$BODY")"
check "extra permission listed" ".extra_permissions[\"hotels.read\"] == \"all\" and .roles == [\"$VISA_ROLE\"]"
VISA="$(login "$VISA_EMAIL" "$PW")"
call GET /api/v1/hotels "$VISA";               expect "the extra permission opens hotels" 200
call GET /api/v1/leads "$VISA";                expect "nothing else" 403
call DELETE "/api/v1/roles/$VISA_ROLE" "$ADM"; expect "a role in use cannot be removed" 409
call POST /api/v1/users "$ADM" "{\"email\":\"own.$RUN_ID@agency.test\",\"full_name\":\"X\",\"password\":\"$PW\",\"roles\":[\"owner\"]}"
expect "only an Owner makes someone an Owner" 403
OWNER_ID="$(jq -r .id <<<"$(curl -s "$BASE_URL/api/v1/auth/me" -H "authorization: Bearer $OWNER")")"
call POST "/api/v1/users/$OWNER_ID/reset-password" "$ADM"; expect "an administrator cannot reset the Owner's password" 403
call PATCH "/api/v1/users/$OWNER_ID" "$ADM" '{"full_name":"Someone Else"}'; expect "or rename the Owner" 403
call POST "/api/v1/users/$VISA_ID/reset-password" "$ADM"; expect "reset a password" 200
TEMP_PW="$(jq -r .temporary_password <<<"$BODY")"
check "a temporary password is shown once" '(.temporary_password | length) == 16'
call GET /api/v1/auth/me "$VISA";              expect "the reset signs the person out" 401
call POST /api/v1/auth/login "" "{\"email\":\"$VISA_EMAIL\",\"password\":\"$TEMP_PW\"}"
expect "sign in with the temporary password" 200
check "and choose a new one" '.user.must_change_password == true'
VISA="$(jq -r .token <<<"$BODY")"
call POST /api/v1/auth/password "$VISA" "{\"current_password\":\"$TEMP_PW\",\"new_password\":\"visa-clerk-password-2\"}"
expect "the person picks their own password" 204
call GET /api/v1/auth/me "$VISA"
check "no longer asked to change it" '.must_change_password == false'
call PATCH "/api/v1/users/$VISA_ID" "$ADM" '{"is_active":false}'; expect "deactivate an employee" 200
call PATCH "/api/v1/users/$VISA_ID" "$ADM" '{"is_active":true,"roles":[]}'; expect "reactivate and take the role away" 200
call DELETE "/api/v1/roles/$VISA_ROLE" "$ADM"; expect "an unused custom role can be removed" 204
call DELETE /api/v1/roles/sales_executive "$ADM"; expect "built-in roles stay" 409
call GET "/api/v1/audit?entity_type=role&entity_id=$VISA_ROLE" "$OWNER"
check "role changes are audited" '([.data[].action] | index("role.create") != null and index("role.update") != null and index("role.delete") != null)'

call POST /api/v1/hotels "$SO" "{\"name\":\"Lakeside Test Hotel $RUN_ID\",\"city\":\"Chicago\",\"state\":\"Illinois\",\"postal_code\":\"60601\",\"country\":\"US\",\"is_demo\":true}"
expect "a hotel with a US address" 201
check "state, postal code and demo flag" '.state == "Illinois" and .postal_code == "60601" and .is_demo == true'
call GET "/api/v1/hotels?near_city=chicago" "$SO"
check "hotels in the show's city come first" '.data[0].city == "Chicago"'


call POST /api/v1/auth/logout "$MGR";          expect "logout" 204
call GET /api/v1/auth/me "$MGR";               expect "logged-out token rejected" 401

echo
if (( failures > 0 )); then
    echo "$failures check(s) failed"
    exit 1
fi
echo "all checks passed"
