#!/usr/bin/env bash
# Creates a small demo team and sample sales data (fictional events, leads, clients and deals)
# through the API, so every record is validated and audited like a real one.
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

# --- Sample sales data (all company and event names are fictional) ---------------------------
signin() {
  curl -fsS -X POST "$BASE_URL/api/v1/auth/login" -H 'content-type: application/json' \
    -d "$(jq -n --arg e "$1@$DOMAIN" --arg p "$DEMO_PASSWORD" '{email:$e,password:$p}')" | jq -r .token
}
send() {  # token method path json -> response body
  curl -fsS -X "$2" "$BASE_URL/api/v1$3" -H "authorization: Bearer $1" -H 'content-type: application/json' -d "$4"
}
day() { date -u -d "$1" +%F; }
at() { date -u -d "$1" +%Y-%m-%dT%H:%M:%SZ; }

research="$(signin sara.nabil)"
manager="$(signin layla.hassan)"
omar="$(signin omar.farouk)"
daniel="$(signin daniel.reed)"
omar_id="$(curl -fsS "$BASE_URL/api/v1/auth/me" -H "authorization: Bearer $omar" | jq -r .id)"
daniel_id="$(curl -fsS "$BASE_URL/api/v1/auth/me" -H "authorization: Bearer $daniel" | jq -r .id)"

event() {  # name city country start-offset days industry visitors -> id (approved by the owner)
  local start end id
  start="$(day "$4")"; end="$(day "$4 + $5 days")"
  id="$(send "$research" POST /events "$(jq -n --arg n "$1" --arg c "$2" --arg k "$3" --arg s "$start" \
        --arg e "$end" --arg i "$6" --argjson v "$7" \
        '{name:$n, city:$c, country:$k, start_date:$s, end_date:$e, industry:$i, expected_visitors:$v}')" | jq -r .id)"
  send "$token" POST "/events/$id/status" '{"status":"approved"}' >/dev/null
  echo "$id"
}
ev_health="$(event "Gulf Health Expo 2027" Dubai AE "+75 days" 3 Healthcare 55000)"
ev_food="$(event "Dubai Food Show 2027" Dubai AE "+100 days" 4 "Food and beverage" 90000)"
ev_travel="$(event "Berlin Travel Fair 2027" Berlin DE "+120 days" 4 Tourism 110000)"
ev_build="$(event "Riyadh Build Expo 2027" Riyadh SA "+150 days" 3 Construction 40000)"
send "$research" POST /events "$(jq -n --arg s "$(day '+200 days')" --arg e "$(day '+203 days')" \
  '{name:"Hannover Industry Week 2027", city:"Hannover", country:"DE", start_date:$s, end_date:$e, industry:"Manufacturing"}')" >/dev/null

lead() {  # event company contact email country -> id (in the unassigned pool)
  send "$research" POST /leads "$(jq -n --arg ev "$1" --arg c "$2" --arg n "$3" --arg m "$4" --arg k "$5" \
    '{event_id:$ev, company_name:$c, contact_name:$n, contact_email:$m, country:$k, source:"exhibitor_list", owner_id:null}')" | jq -r .id
}
l1="$(lead "$ev_health" "Northwind Medical GmbH" "Anna Weber" "anna.weber@northwind-medical.test" DE)"
l2="$(lead "$ev_health" "Nordic Dental AB" "Erik Lund" "erik@nordicdental.test" SE)"
l3="$(lead "$ev_health" "Nile Pharma Group" "Hany Mostafa" "hany@nilepharma.test" EG)"
l4="$(lead "$ev_food" "Atlas Foods SA" "Youssef Benali" "y.benali@atlasfoods.test" MA)"
l5="$(lead "$ev_food" "Pacific Snacks Ltd" "Grace Chen" "grace@pacificsnacks.test" SG)"
l6="$(lead "$ev_travel" "Alpine Tours AG" "Lukas Meier" "lukas@alpinetours.test" CH)"
l7="$(lead "$ev_build" "Desert Steel Co" "Faisal Al-Harbi" "faisal@desertsteel.test" SA)"
lead "$ev_build" "Orion Cranes Inc" "Mark Davis" "mark@orioncranes.test" US >/dev/null
lead "$ev_travel" "Lisbon Coach Lines" "Ana Costa" "ana@lisboncoach.test" PT >/dev/null

for l in "$l1" "$l2" "$l3" "$l7"; do send "$manager" POST "/leads/$l/assign" "{\"owner_id\":\"$omar_id\"}" >/dev/null; done
for l in "$l4" "$l5" "$l6"; do send "$manager" POST "/leads/$l/assign" "{\"owner_id\":\"$daniel_id\"}" >/dev/null; done

send "$omar" PATCH "/leads/$l2" '{"status":"contacted"}' >/dev/null
send "$omar" POST /activities "$(jq -n --arg id "$l2" --arg d "$(at '+2 days 09:00')" \
  '{entity_type:"lead", entity_id:$id, kind:"task", subject:"Send hotel options near the venue", due_at:$d}')" >/dev/null
send "$omar" POST /activities "$(jq -n --arg id "$l3" --arg d "$(at '-1 days 10:00')" \
  '{entity_type:"lead", entity_id:$id, kind:"task", subject:"Call to confirm group size", due_at:$d}')" >/dev/null
send "$daniel" PATCH "/leads/$l6" '{"status":"disqualified","disqualify_reason":"Books travel in-house"}' >/dev/null

convert() {  # token lead value rooms nights -> opportunity id
  send "$1" POST "/leads/$2/convert" "$(jq -n --arg v "$3" --argjson r "$4" --argjson n "$5" \
    '{estimated_value:$v, currency:"USD", rooms:$r, nights:$n}')" | jq -r .opportunity.id
}
o1="$(convert "$omar" "$l1" 48000 40 4)"
o2="$(convert "$omar" "$l7" 72500 55 5)"
o3="$(convert "$daniel" "$l4" 31200 24 5)"
o4="$(convert "$daniel" "$l5" 18900 15 4)"
send "$omar" PATCH "/opportunities/$o1" "$(jq -n --arg d "$(day '+20 days')" '{stage:"proposal", expected_close:$d}')" >/dev/null
send "$omar" POST /activities "$(jq -n --arg id "$o1" \
  '{entity_type:"opportunity", entity_id:$id, kind:"call", subject:"Discussed room block and transfers", body:"Wants 4-star hotels within 15 minutes of the venue."}')" >/dev/null
send "$omar" PATCH "/opportunities/$o2" "$(jq -n --arg d "$(day '+35 days')" '{stage:"negotiation", expected_close:$d}')" >/dev/null
send "$daniel" PATCH "/opportunities/$o3" '{"stage":"won"}' >/dev/null
send "$daniel" PATCH "/opportunities/$o4" '{"stage":"lost","lost_reason":"Budget moved to next year"}' >/dev/null
echo "Sample events, leads, clients and deals created"
