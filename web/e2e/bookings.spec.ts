import { expect, test, type APIRequestContext } from "@playwright/test";
import { apiToken, createUser, ensureEnglish, owner, signIn, uniqueEmail } from "./helpers";

const runId = `${Date.now()}${Math.floor(Math.random() * 1000)}`;
const isoDay = (offset: number) => new Date(Date.now() + offset * 86_400_000).toISOString().slice(0, 10);

// Setup through the API: a deal whose quote for 3 rooms the client accepted and an operations
// agent to run the booking. Sales creates the booking on screen once the client has paid.
async function setup(request: APIRequestContext) {
  const token = await apiToken(request, owner.email, owner.password);
  const as = (t: string) => ({ authorization: `Bearer ${t}` });
  const call = async (t: string, method: "post" | "patch", path: string, data: object, status = 201) => {
    const res = await request[method](`/api/v1${path}`, { data, headers: as(t) });
    expect(res.status(), await res.text()).toBe(status);
    return res.json();
  };
  const event = await call(token, "post", "/events", { name: `Booking Expo ${runId}`, city: "Riyadh", country: "SA", start_date: isoDay(60), end_date: isoDay(62) });
  await call(token, "post", `/events/${event.id}/status`, { status: "approved" }, 200);
  const hotel = await call(token, "post", "/hotels", { name: `Booking Hotel ${runId}`, city: "Riyadh", country: "SA", stars: 4, phone: "+966 11 555 0100" });
  await call(token, "post", "/room-blocks", {
    hotel_id: hotel.id, event_id: event.id, room_type: "Twin", rooms: 20,
    check_in: isoDay(59), check_out: isoDay(62), net_rate: "150", currency: "USD", status: "contracted",
  });
  const execEmail = uniqueEmail("book.exec");
  const exec = await createUser(request, token, { email: execEmail, full_name: "Booking Exec", password: "sales-password-123", department: "sales", roles: ["sales_executive"] });
  const opsEmail = uniqueEmail("book.ops");
  await createUser(request, token, { email: opsEmail, full_name: "Ops Agent", password: "ops-password-123", department: "operations", roles: ["operations_agent"] });
  const company = await call(token, "post", "/companies", { name: `Booking Client ${runId}`, owner_id: exec.id });
  const deal = await call(token, "post", "/opportunities", { title: `Booking Deal ${runId}`, company_id: company.id, event_id: event.id, currency: "USD", owner_id: exec.id });

  const sales = await apiToken(request, execEmail, "sales-password-123");
  const quote = await call(sales, "post", "/quotes", { opportunity_id: deal.id, currency: "USD" });
  const blocks = await (await request.get(`/api/v1/room-blocks?event_id=${event.id}`, { headers: as(sales) })).json();
  await call(sales, "post", `/quotes/${quote.id}/lines`, { kind: "room", room_block_id: blocks.data[0].id, quantity: 3 });
  for (const verb of ["submit", "send", "accept"]) await call(sales, "post", `/quotes/${quote.id}/${verb}`, {}, 200);
  return { opsEmail, execEmail, quoteId: quote.id as string, client: company.name as string, hotelName: hotel.name as string };
}

test("sales books the paid deal; operations confirm the rooms, paste the rooming list, seat guests and print vouchers", async ({ page, request }) => {
  const { opsEmail, execEmail, quoteId, client, hotelName } = await setup(request);

  // Sales records the deposit and creates the booking from the accepted quote.
  await signIn(page, execEmail, "sales-password-123");
  await ensureEnglish(page);
  await page.goto(`/quotes/${quoteId}`);
  await page.getByRole("button", { name: "Create booking" }).click();
  const form = page.getByTestId("create-booking-form");
  await form.getByLabel("Payment").selectOption("deposit");
  await form.getByLabel(/Amount paid/).fill("450");
  await form.getByLabel("Number of guests").fill("5");
  await form.getByLabel("Special requests").fill("Quiet rooms, high floor");
  await form.getByRole("button", { name: "Create booking" }).click();
  await expect(page.getByTestId("booking-status")).toContainText("Pending");
  await expect(page.getByTestId("booking-status")).toContainText("Deposit paid");
  await expect(page.getByTestId("booking-details")).toContainText("Quiet rooms, high floor");
  await expect(page.getByRole("button", { name: "Start processing" })).toHaveCount(0);
  await page.getByRole("button", { name: /Sign out/ }).click();

  await signIn(page, opsEmail, "ops-password-123");
  await ensureEnglish(page);
  await page.getByRole("link", { name: "Bookings" }).click();
  await page.getByRole("tab", { name: "All" }).click();
  await page.getByTestId("bookings-table").getByRole("link", { name: new RegExp(client) }).click();
  await expect(page.getByRole("heading", { level: 1 })).toContainText("Booking B-");
  await expect(page.getByTestId("booking-status")).toContainText("Hotel confirmed 0 of 3 rooms");
  await page.getByRole("button", { name: "Start processing" }).click();
  await expect(page.getByTestId("booking-status")).toContainText("Processing");

  // Confirming too early says what is missing.
  await page.getByRole("button", { name: "Confirm booking" }).click();
  await expect(page.getByRole("alert")).toContainText("confirmation number");

  await page.getByTestId("booking-rooms").getByRole("button", { name: `Edit rooms at ${hotelName}` }).click();
  await page.getByTestId("room-form").getByLabel("Hotel confirmation").fill("RYD-4471");
  await page.getByTestId("room-form").getByRole("button", { name: "Save" }).click();
  await expect(page.getByTestId("booking-status")).toContainText("Hotel confirmed 3 of 3 rooms");

  await page.getByRole("button", { name: "Paste from a spreadsheet" }).click();
  await page.getByTestId("import-form").getByLabel("Guests, one per line").fill(
    "Name\tEmail\nLina Haddad\tlina@example.com\nOmar Saleh\nسارة يوسف\nKarim Nabil\nDina Fahmy\n",
  );
  await page.getByTestId("import-form").getByRole("button", { name: "Add guests" }).click();
  await expect(page.getByRole("status")).toContainText("5 guests added");
  await expect(page.getByTestId("unassigned")).toContainText("5 guests without a room");

  await page.getByRole("button", { name: "Seat them automatically" }).click();
  await expect(page.getByTestId("unassigned")).toHaveCount(0);
  await expect(page.getByTestId("booking-status")).toContainText("Named 3 of 3 rooms");

  await page.getByRole("button", { name: "Confirm booking" }).click();
  await expect(page.getByTestId("booking-status")).toContainText("Confirmed");

  await page.getByRole("link", { name: "Vouchers" }).click();
  await expect(page.getByTestId("vouchers").locator("article")).toHaveCount(3);
  await expect(page.getByTestId("vouchers")).toContainText("RYD-4471");
  await expect(page.getByTestId("vouchers")).toContainText("Lina Haddad");
});
