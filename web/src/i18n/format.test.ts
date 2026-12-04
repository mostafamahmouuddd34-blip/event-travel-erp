import { formatNumber, formatRelative } from "./format";

describe("formatting", () => {
  it("uses Western digits in Arabic", () => {
    expect(formatNumber(1234, "ar")).toMatch(/1[,٬]?234/);
    expect(formatNumber(1234, "ar")).not.toMatch(/[٠-٩]/);
  });
  it("describes recent times relatively", () => {
    const now = Date.parse("2026-12-02T12:00:00Z");
    expect(formatRelative("2026-12-02T11:00:00Z", "en", now)).toBe("1 hour ago");
    expect(formatRelative(null, "en", now)).toBe("—");
  });
});
