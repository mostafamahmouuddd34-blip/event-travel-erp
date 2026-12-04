import { changedFields } from "./diff";

describe("changedFields", () => {
  it("lists only fields whose value changed, sorted", () => {
    expect(
      changedFields(
        { full_name: "سارة أحمد", roles: ["sales_executive"], locale: "ar" },
        { full_name: "Sara Ahmed", roles: ["operations_agent", "sales_executive"], locale: "ar" },
      ),
    ).toEqual([
      { field: "full_name", before: "سارة أحمد", after: "Sara Ahmed" },
      { field: "roles", before: "sales_executive", after: "operations_agent, sales_executive" },
    ]);
  });
  it("handles creation (no before) and nulls", () => {
    expect(changedFields(null, { department: null, is_active: true })).toEqual([
      { field: "is_active", before: "—", after: "true" },
    ]);
  });
});
