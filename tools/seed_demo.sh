#!/usr/bin/env bash
# Creates a small demo team through the API (so every account is audited like a real one).
# For local trials and screenshots only; never run against production.
#   BASE_URL=http://localhost:8080 OWNER_EMAIL=... OWNER_PASSWORD=... DEMO_PASSWORD=... tools/seed_demo.sh
set -euo pipefail

BASE_URL="${BASE_URL:-http://localhost:8080}"
OWNER_EMAIL="${OWNER_EMAIL:?set OWNER_EMAIL}"
OWNER_PASSWORD="${OWNER_PASSWORD:?set OWNER_PASSWORD}"
DEMO_PASSWORD="${DEMO_PASSWORD:?set DEMO_PASSWORD (12+ characters) for the demo accounts}"
DOMAIN="${DEMO_DOMAIN:-demo.agency.test}"

token="$(curl -fsS -X POST "$BASE_URL/api/v1/auth/login" -H 'content-type: application/json' \
  -d "$(jq -n --arg e "$OWNER_EMAIL" --arg p "$OWNER_PASSWORD" '{email:$e,password:$p}')" | jq -r .token)"

create() {  # email-local full-name department locale manager-id roles-json
  local body
  body="$(jq -n --arg e "$1@$DOMAIN" --arg n "$2" --arg d "$3" --arg l "$4" --arg m "$5" \
      --arg p "$DEMO_PASSWORD" --argjson r "$6" \
      '{email:$e, full_name:$n, department:$d, locale:$l, password:$p, roles:$r}
       + (if $m == "" then {} else {manager_id:$m} end)')"
  curl -fsS -X POST "$BASE_URL/api/v1/users" -H "authorization: Bearer $token" \
       -H 'content-type: application/json' -d "$body" | jq -r .id
}

sales_mgr="$(create layla.hassan "ليلى حسن" sales ar "" '["sales_manager"]')"
create omar.farouk "عمر فاروق" sales ar "$sales_mgr" '["sales_executive"]' >/dev/null
create daniel.reed "Daniel Reed" sales en "$sales_mgr" '["sales_executive"]' >/dev/null
create sara.nabil "سارة نبيل" research ar "" '["researcher"]' >/dev/null
create kevin.lee "Kevin Lee" leads en "" '["researcher"]' >/dev/null
create mona.adel "منى عادل" hotels ar "" '["sourcing_officer"]' >/dev/null
create james.carter "James Carter" pricing en "" '["pricing_analyst"]' >/dev/null
create youssef.samir "يوسف سمير" operations ar "" '["operations_agent"]' >/dev/null
echo "Demo team created under @$DOMAIN"
