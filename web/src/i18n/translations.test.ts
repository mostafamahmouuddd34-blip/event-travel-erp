import en from "./en.json";
import ar from "./ar.json";

// Flattens nested translations to [path, text] pairs (permission keys contain dots, so the
// path is joined with " > ").
function flat(obj: object, prefix = ""): [string, string][] {
  return Object.entries(obj).flatMap(([k, v]): [string, string][] =>
    v && typeof v === "object" ? flat(v, `${prefix}${k} > `) : [[`${prefix}${k}`, String(v)]],
  );
}
const keys = (obj: object) => flat(obj).map(([k]) => k);

// Codes the C++ API can return (docs/api.md); each needs a sentence in both languages.
const apiErrorCodes = [
  "invalid_json", "missing_field", "invalid_field", "invalid_email", "password_too_short",
  "password_too_long", "unknown_role", "unknown_department", "unauthenticated",
  "invalid_credentials", "forbidden", "cannot_grant", "cannot_deactivate_self", "not_found",
  "already_exists", "account_locked", "invalid_locale", "invalid_reference",
  // Phase 2: events, leads, CRM and pipeline
  "invalid_dates", "reason_required", "use_convert", "lead_converted", "lead_disqualified",
  "company_exists", "invalid_owner", "invalid_contact", "invalid_event", "too_long",
  // Phase 3: hotels, pricing and quotes
  "rooms_below_sold", "block_in_use", "invalid_hotel", "invalid_block", "fx_missing",
  "not_enough_rooms", "deal_has_no_event", "deal_closed", "quote_locked", "invalid_status",
  "quote_empty", "self_approval", "currency_locked", "base_currency",
  "rooms_unconfirmed", "names_missing", "room_full", "rooms_in_use", "stay_not_over", "booking_locked",
  "too_many_guests", "invalid_row",
  // Phase 5: booking workflow, staff accounts and roles
  "payment_required", "quote_not_accepted", "booking_exists", "owner_protected", "role_protected",
  "role_in_use", "role_exists", "unknown_permission", "username_taken", "invalid_username",
  "use_change_password",
];

const seededRoles = [
  "owner", "department_manager", "researcher", "sales_executive", "sales_manager",
  "sourcing_officer", "pricing_analyst", "operations_agent", "accountant", "finance_manager", "hr_officer",
  "sales_support", "booking_agent", "back_office", "administrator",
];

describe("translations", () => {
  it("English and Arabic define exactly the same keys", () => {
    expect(keys(ar).sort()).toEqual(keys(en).sort());
  });
  it("no Arabic value is left empty or in English", () => {
    const enFlat = Object.fromEntries(flat(en));
    const untranslated = flat(ar)
      // Language names are intentionally shown in their own language.
      .filter(([k, value]) => k !== "common > switch_language" && (value === "" || (value === enFlat[k] && /[a-z]{3}/i.test(value))))
      .map(([k]) => k);
    expect(untranslated).toEqual([]);
  });
  it("covers every API error code and seeded role", () => {
    for (const code of apiErrorCodes) {
      expect(en.errors).toHaveProperty(code);
      expect(ar.errors).toHaveProperty(code);
    }
    for (const role of seededRoles) {
      expect(en.roles).toHaveProperty(role);
      expect(ar.roles).toHaveProperty(role);
    }
  });
});
