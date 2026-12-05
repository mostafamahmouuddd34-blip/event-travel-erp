import { expect, test, type APIRequestContext } from "@playwright/test";
import { apiToken, createUser, ensureEnglish, owner, signIn, uniqueEmail } from "./helpers";

const runId = `${Date.now()}${Math.floor(Math.random() * 1000)}`;
const isoDay = (offset: number) => new Date(Date.now() + offset * 86_400_000).toISOString().slice(0, 10);

// Setup through the API: an approved event, a hotel with a contracted block priced in euros,
// and a deal for that event owned by a new sales executive.
async function setup(request: APIRequestContext, tag: string) {
  const id = `${runId}${tag}`;
  const token = await apiToken(request, owner.email, owner.password);
  const headers = { authorization: `Bearer ${token}` };
  const post = async (path: string, data: object, status = 201) => {
    const res = await request.post(`/api/v1${path}`, { data, headers });
    expect(res.status(), await res.text()).toBe(status);
    return res.json();
  };
  const event = await post("/events", { name: `Quote Expo ${id}`, city: "Dubai", country: "AE", start_date: isoDay(90), end_date: isoDay(93) });
  await post(`/events/${event.id}/status`, { status: "approved" }, 200);
  const hotel = await post("/hotels", { name: `Quote Hotel ${id}`, city: "Dubai", country: "AE", stars: 5 });
  const put = await request.put("/api/v1/pricing/fx", { data: { currency: "EUR", usd_rate: "1.10" }, headers });
  expect(put.ok()).toBeTruthy();
  await post("/room-blocks", {
    hotel_id: hotel.id, event_id: event.id, room_type: "Deluxe double", rooms: 50,
    check_in: isoDay(89), check_out: isoDay(93), net_rate: "180", currency: "EUR", attrition_pct: 20, status: "contracted",
  });
  const email = uniqueEmail("quote.exec");
  const exec = await createUser(request, token, { email, full_name: "Quote Exec", password: "sales-password-123", department: "sales", roles: ["sales_executive"] });
  const company = await post("/companies", { name: `Quote Client ${id}`, owner_id: exec.id });
  const deal = await post("/opportunities", { title: `Quote Deal ${id}`, company_id: company.id, event_id: event.id, currency: "USD", owner_id: exec.id });
  return { email, dealId: deal.id as string, hotelName: hotel.name as string, client: company.name as string };
}

test("a quote with a large discount waits for approval, then is sent and accepted", async ({ browser, request }) => {
  const { email, dealId, hotelName, client } = await setup(request, "a");

  const sales = await browser.newPage();
  await signIn(sales, email, "sales-password-123");
  await ensureEnglish(sales);
  await sales.goto(`/pipeline/${dealId}`);
  await sales.getByTestId("deal-quotes").getByRole("button", { name: "New quote" }).click();
  await expect(sales.getByRole("heading", { level: 1 })).toContainText("Quote Q-");

  // 40 rooms at the list price: 180 EUR x 1.10 = 198 USD cost, plus the default 20% markup.
  await sales.getByTestId("quote-lines").getByRole("button", { name: "Add rooms" }).click();
  const rooms = sales.getByTestId("room-line-form");
  await rooms.getByLabel("Room block").selectOption({ label: `${hotelName} · Deluxe double · 50 left` });
  await rooms.getByLabel("Rooms", { exact: true }).fill("40");
  await rooms.getByRole("button", { name: "Add" }).click();
  const lines = sales.getByTestId("quote-lines");
  await expect(lines).toContainText("$237.60");
  await expect(lines).toContainText("$38,016");
  // Sales never see the hotel's cost.
  await expect(sales.getByText("Unit cost")).toHaveCount(0);

  await sales.getByTestId("quote-totals").getByRole("button", { name: "Edit" }).click();
  await sales.getByTestId("terms-form").getByLabel("Discount (%)").fill("8");
  await sales.getByTestId("terms-form").getByRole("button", { name: "Save" }).click();
  await expect(sales.getByTestId("quote-totals")).toContainText("$34,974.72");

  await sales.getByRole("button", { name: "Submit" }).click();
  await expect(sales.getByRole("status")).toContainText("submitted");
  await expect(sales.getByTestId("approvals")).toContainText("Discount: waiting");
  await expect(sales.getByTestId("approvals")).toContainText("Margin: waiting");
  await expect(sales.getByRole("button", { name: "Approve" })).toHaveCount(0);
  const quoteUrl = sales.url();

  // The owner holds both approvals and sees the cost.
  const boss = await browser.newPage();
  await signIn(boss, owner.email, owner.password);
  await ensureEnglish(boss);
  await boss.goto("/quotes");
  await boss.getByRole("tab", { name: "Waiting for me" }).click();
  await expect(boss.getByTestId("quotes-table")).toContainText(client);
  await boss.goto(quoteUrl);
  await expect(boss.getByTestId("quote-cost")).toContainText("$31,680");
  await boss.getByRole("button", { name: "Approve" }).click();
  await expect(boss.getByRole("status")).toContainText("Approval recorded");
  await expect(boss.locator(".quote-status")).toContainText("Approved");
  await boss.close();

  await sales.reload();
  await sales.getByRole("button", { name: "Mark as sent" }).click();
  await expect(sales.locator(".quote-status")).toContainText("Sent");
  await sales.getByRole("button", { name: "Client accepted" }).click();
  await expect(sales.getByRole("status")).toContainText("The rooms are sold and the deal is won");

  await sales.goto(`/pipeline/${dealId}`);
  await expect(sales.getByTestId("deal-details")).toContainText("Won");
  await expect(sales.getByTestId("deal-quotes")).toContainText("Accepted");
  await sales.close();
});

test("sourcing sees pickup and exposure on the inventory page", async ({ page, request }) => {
  const { hotelName } = await setup(request, "b");
  await signIn(page, owner.email, owner.password);
  await ensureEnglish(page);
  await page.getByRole("link", { name: "Hotels" }).click();
  await page.getByRole("link", { name: "Room inventory" }).click();
  const row = page.getByTestId("blocks-table").getByRole("row").filter({ hasText: hotelName });
  await expect(row).toContainText("0 of 50 sold");
  // 50 rooms, 20% allowance: 40 to sell, 4 nights at 180 EUR.
  await expect(row).toContainText("€28,800");
  await expect(row).toContainText("40 rooms to sell");
});
