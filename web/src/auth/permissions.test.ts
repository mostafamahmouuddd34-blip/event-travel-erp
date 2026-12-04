import { can } from "./permissions";

const me = { permissions: { "users.read": "team", "audit.read": "all" } as const };

describe("can", () => {
  it("allows when the scope is wide enough", () => {
    expect(can(me, "users.read")).toBe(true);
    expect(can(me, "users.read", "team")).toBe(true);
    expect(can(me, "audit.read", "all")).toBe(true);
  });
  it("refuses a narrower scope or a missing permission", () => {
    expect(can(me, "users.read", "department")).toBe(false);
    expect(can(me, "users.manage")).toBe(false);
    expect(can(null, "users.read")).toBe(false);
  });
});
