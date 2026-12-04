import { totalsByCurrency } from "./PipelinePage";
import type { Opportunity } from "../../api/sales";
import { formatDate, formatMoney, formatTotals } from "../../i18n/format";

const deal = (estimated_value: string, currency: string) => ({ estimated_value, currency }) as Opportunity;

describe("pipeline totals", () => {
  it("adds exact decimal amounts per currency without float drift", () => {
    expect(totalsByCurrency([deal("0.10", "USD"), deal("0.20", "USD"), deal("1000.05", "EUR")])).toEqual({
      USD: "0.30",
      EUR: "1000.05",
    });
  });
  it("formats money and keeps currencies apart", () => {
    expect(formatMoney("48000.00", "USD", "en")).toBe("$48,000");
    expect(formatMoney("12.5", "USD", "en")).toBe("$12.50");
    expect(formatTotals({ USD: "48000.00", EUR: "0.00" }, "en")).toBe("$48,000");
    expect(formatMoney("48000.00", "USD", "ar")).not.toMatch(/[٠-٩]/);
  });
  it("shows calendar dates as written, whatever the time zone", () => {
    expect(formatDate("2027-01-25", "en")).toBe("Jan 25, 2027");
  });
});
