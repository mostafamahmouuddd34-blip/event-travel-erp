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
check "11 system roles" '(.data | length) == 11'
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
check "owner dashboard has people, roles, security" '.people.scope == "all" and (.roles | length) == 11 and .security.scope == "all"'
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

call POST /api/v1/auth/logout "$MGR";          expect "logout" 204
call GET /api/v1/auth/me "$MGR";               expect "logged-out token rejected" 401

echo
if (( failures > 0 )); then
    echo "$failures check(s) failed"
    exit 1
fi
echo "all checks passed"
