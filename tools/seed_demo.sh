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
create hala.mansour "هالة منصور" finance ar "" '["finance_manager"]' >/dev/null
echo "Demo team created under @$DOMAIN"

# --- Sample sales data (all company and event names are fictional) ---------------------------
signin() {
  curl -fsS -X POST "$BASE_URL/api/v1/auth/login" -H 'content-type: application/json' \
    -d "$(jq -n --arg e "$1@$DOMAIN" --arg p "$DEMO_PASSWORD" '{email:$e,password:$p}')" | jq -r .token
}
send() {  # token method path [json] -> response body
  local data=()
  [[ -n "${4:-}" ]] && data=(-d "$4")
  curl -fsS -X "$2" "$BASE_URL/api/v1$3" -H "authorization: Bearer $1" -H 'content-type: application/json' "${data[@]}"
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

# --- Hotels, room blocks, pricing and quotes (all hotel names are fictional) -----------------
sourcing="$(signin mona.adel)"
pricing="$(signin james.carter)"
hotel() {  # name city country stars contact -> id
  send "$sourcing" POST /hotels "$(jq -n --arg n "$1" --arg c "$2" --arg k "$3" --argjson s "$4" --arg p "$5" \
    '{name:$n, city:$c, country:$k, stars:$s, contact_name:$p}')" | jq -r .id
}
block() {  # hotel event room-type rooms check-in-offset check-out-offset net currency release-offset attrition status km -> id
  send "$sourcing" POST /room-blocks "$(jq -n --arg h "$1" --arg e "$2" --arg t "$3" --argjson r "$4" \
    --arg ci "$(day "$5")" --arg co "$(day "$6")" --arg n "$7" --arg c "$8" --arg rel "$(day "$9")" \
    --argjson a "${10}" --arg st "${11}" --arg km "${12}" \
    '{hotel_id:$h, event_id:$e, room_type:$t, rooms:$r, check_in:$ci, check_out:$co, net_rate:$n,
      currency:$c, release_date:$rel, attrition_pct:$a, status:$st, distance_km:$km, breakfast:true,
      cancellation_terms:"Free cancellation until the release date; 80% of unsold rooms below the allowance after it."}')" | jq -r .id
}
h1="$(hotel "Creekside Grand Hotel" Dubai AE 5 "Rania Saleh")"
h2="$(hotel "Marina Pearl Hotel" Dubai AE 4 "Imran Qureshi")"
h3="$(hotel "Al Waha Suites" Dubai AE 4 "Khalid Nasser")"
h4="$(hotel "Najd Plaza Hotel" Riyadh SA 4 "Abdullah Al-Qahtani")"
h5="$(hotel "Spree Garden Hotel" Berlin DE 4 "Jana Fischer")"

send "$pricing" PUT /pricing/fx '{"currency":"AED","usd_rate":"0.27229"}' >/dev/null
send "$pricing" PUT /pricing/fx '{"currency":"SAR","usd_rate":"0.26667"}' >/dev/null
send "$pricing" PUT /pricing/fx '{"currency":"EUR","usd_rate":"1.08"}' >/dev/null
send "$pricing" PUT /pricing/rules "$(jq -n --arg e "$ev_health" '{event_id:$e, markup_pct:"18", floor_pct:"10", discount_limit_pct:"5"}')" >/dev/null

b1="$(block "$h1" "$ev_health" "Deluxe king" 60 "+74 days" "+77 days" 780 AED "+20 days" 20 contracted 1.2)"
b2="$(block "$h2" "$ev_health" "Superior double" 40 "+74 days" "+77 days" 560 AED "+40 days" 15 contracted 3.5)"
block "$h3" "$ev_food" "One-bedroom suite" 30 "+99 days" "+103 days" 690 AED "+60 days" 10 tentative 2.0 >/dev/null
b4="$(block "$h4" "$ev_build" "Executive double" 70 "+149 days" "+152 days" 640 SAR "+100 days" 20 contracted 0.8)"
block "$h5" "$ev_travel" "Classic double" 50 "+119 days" "+123 days" 145 EUR "+80 days" 20 contracted 4.1 >/dev/null

quote() {  # token opportunity -> id
  send "$1" POST /quotes "$(jq -n --arg o "$2" '{opportunity_id:$o, currency:"USD"}')" | jq -r .id
}
line() {  # token quote json
  send "$1" POST "/quotes/$2/lines" "$3" >/dev/null
}
# Northwind Medical: rooms in two hotels plus services, 7% off: waits for the sales manager.
q1="$(quote "$omar" "$o1")"
line "$omar" "$q1" "$(jq -n --arg b "$b1" '{kind:"room", room_block_id:$b, quantity:25}')"
line "$omar" "$q1" "$(jq -n --arg b "$b2" '{kind:"room", room_block_id:$b, quantity:15}')"
line "$omar" "$q1" '{"kind":"transfer","description":"Airport transfers, both ways","quantity":40,"unit_cost":"28","unit_price":"45"}'
line "$omar" "$q1" '{"kind":"pass","description":"Exhibition visitor pass, 3 days","quantity":40,"unit_cost":"60","unit_price":"75"}'
send "$omar" PATCH "/quotes/$q1" "$(jq -n --arg d "$(day '+14 days')" '{discount_pct:"7", valid_until:$d, notes:"Rates include breakfast and city tax."}')" >/dev/null
send "$omar" POST "/quotes/$q1/submit" '{}' >/dev/null

# Desert Steel: within the rules, sent and accepted, so the deal is won and rooms are sold.
q2="$(quote "$omar" "$o2")"
line "$omar" "$q2" "$(jq -n --arg b "$b4" '{kind:"room", room_block_id:$b, quantity:45}')"
line "$omar" "$q2" '{"kind":"meeting","description":"Meeting room, half day","quantity":2,"unit_cost":"400","unit_price":"650"}'
send "$omar" POST "/quotes/$q2/submit" '{}' >/dev/null
send "$omar" POST "/quotes/$q2/send" '{}' >/dev/null
send "$omar" POST "/quotes/$q2/accept" '{}' >/dev/null
echo "Sample hotels, room blocks, pricing and quotes created"

# --- Bookings: accepting a quote opened a booking; operations work through it ---------------
ops="$(signin youssef.samir)"
ops_id="$(curl -fsS "$BASE_URL/api/v1/auth/me" -H "authorization: Bearer $ops" | jq -r .id)"
bk2="$(send "$omar" GET "/quotes/$q2" | jq -r .booking_id)"
room2="$(send "$ops" GET "/bookings/$bk2" | jq -r '.rooms[0].id')"
send "$ops" PATCH "/bookings/$bk2" "$(jq -n --arg a "$ops_id" '{assignee_id:$a, notes:"Group arrives on the Saudia flight from Jeddah. Hotel asked for names two weeks ahead."}')" >/dev/null
send "$ops" PATCH "/bookings/$bk2/rooms/$room2" '{"confirmation_no":"NJP-778341"}' >/dev/null
guests="$(printf '%s\n' \
  "Faisal Al-Harbi	faisal@desertsteel.test	+966 50 555 0101	SA" "Khalid Al-Otaibi		+966 50 555 0102	SA" \
  "سلمان الدوسري			SA" "Nora Al-Qahtani	nora@desertsteel.test		SA" "Ahmed Saleh			EG" \
  "Mohammed Rashed			SA" "Tariq Hamdan			JO" "عبدالله الشهري			SA" "Omar Nasser			SA" \
  "Yousef Darwish			EG" "Hassan Al-Zahrani			SA" "Majed Al-Shammari			SA" "Rami Haddad			JO" \
  "Sami Al-Ghamdi			SA" "Bilal Qureshi			PK" "Ibrahim Al-Mutairi			SA" "Ziad Mansour			LB" \
  "Fahad Al-Subaie			SA" "Waleed Karim			EG" "Adel Al-Harthi			SA" "Nabil Farouk			EG" \
  "Saad Al-Malki			SA" "Hamza Yousef			JO" "Turki Al-Anazi			SA" "Kareem Fathy			EG" \
  "Mansour Al-Rasheed			SA" "Jamal Barakat			SY" "Ali Al-Faifi			SA" "Hisham Abdelaziz			EG" "Osama Al-Juhani			SA")"
send "$ops" POST "/bookings/$bk2/guests/import" "$(jq -n --arg t "$guests" '{text:$t}')" >/dev/null
send "$ops" POST "/bookings/$bk2/assign" '{}' >/dev/null

# Nile Pharma: a small group for Gulf Health, names due within the week and the hotel not
# confirmed yet, so it shows up as urgent.
b6="$(block "$h3" "$ev_health" "Deluxe double" 20 "+74 days" "+77 days" 610 AED "+6 days" 0 contracted 2.0)"
o5="$(convert "$omar" "$l3" 9800 6 3)"
q3="$(quote "$omar" "$o5")"
line "$omar" "$q3" "$(jq -n --arg b "$b6" '{kind:"room", room_block_id:$b, quantity:6}')"
send "$omar" POST "/quotes/$q3/submit" '{}' >/dev/null
send "$omar" POST "/quotes/$q3/send" '{}' >/dev/null
send "$omar" POST "/quotes/$q3/accept" '{}' >/dev/null
bk3="$(send "$omar" GET "/quotes/$q3" | jq -r .booking_id)"
send "$ops" POST "/bookings/$bk3/guests/import" "$(jq -n '{text:"Hany Mostafa\thany@nilepharma.test\t+20 100 555 0141\tEG\nDina Samir\t\t\tEG\nKarim Lotfy\t\t\tEG\nMai Ezzat\t\t\tEG\nAmr Gaber\t\t\tEG"}')" >/dev/null
echo "Sample bookings created"
