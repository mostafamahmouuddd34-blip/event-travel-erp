import { expect, test } from "@playwright/test";
import { apiToken, createUser, ensureEnglish, owner, signIn, uniqueEmail } from "./helpers";

const runId = `${Date.now()}${Math.floor(Math.random() * 1000)}`;

function isoDay(offsetDays: number) {
  return new Date(Date.now() + offsetDays * 86_400_000).toISOString().slice(0, 10);
}

test("an event goes from draft to open for sales, and sales only see it once approved", async ({ page, browser, request }) => {
  const name = `E2E Expo ${runId}`;
  await signIn(page, owner.email, owner.password);
  await ensureEnglish(page);
  await page.getByRole("link", { name: "Events" }).click();
  await page.getByRole("button", { name: "Add event" }).click();
  const form = page.getByTestId("event-form");
  await form.getByLabel("Event", { exact: true }).fill(name);
  await form.getByLabel("City", { exact: true }).fill("Dubai");
  await form.getByLabel("Country", { exact: true }).selectOption("AE");
  await form.getByLabel("Start date", { exact: true }).fill(isoDay(60));
  await form.getByLabel("End date", { exact: true }).fill(isoDay(63));
  await form.getByRole("button", { name: "Save" }).click();
  await expect(page.getByRole("status")).toContainText(`${name} was added as a draft`);

  const row = page.getByTestId("events-table").getByRole("row").filter({ hasText: name });
  await expect(row).toContainText("Draft");

  // A sales executive cannot see the draft yet.
  const token = await apiToken(request, owner.email, owner.password);
  const email = uniqueEmail("sales.exec");
  await createUser(request, token, { email, full_name: "E2E Sales Exec", password: "sales-password-123", department: "sales", roles: ["sales_executive"] });
  const sales = await browser.newPage();
  await signIn(sales, email, "sales-password-123");
  await sales.goto("/events");
  await sales.getByLabel("Upcoming only").uncheck();
  await expect(sales.getByTestId("events-table")).not.toContainText(name);

  await row.getByRole("button", { name: `Approve ${name}` }).click();
  await expect(page.getByRole("status")).toContainText(`${name} is now open for sales`);
  await expect(row).toContainText("Open for sales");

  await sales.reload();
  await expect(sales.getByTestId("events-table")).toContainText(name);
  await sales.close();
});

test("a lead is worked, converted into a client and deal, and the deal is moved to won", async ({ page }) => {
  const company = `E2E Medical ${runId}`;
  await signIn(page, owner.email, owner.password);
  await ensureEnglish(page);

  await page.getByRole("link", { name: "Leads" }).click();
  await page.getByRole("button", { name: "Add lead" }).click();
  const form = page.getByTestId("lead-form");
  await form.getByLabel("Company", { exact: true }).fill(company);
  await form.getByLabel("Contact", { exact: true }).fill("Anna Weber");
  await form.getByLabel("Email", { exact: true }).fill(`anna.${runId}@e2e.test`);
  await form.getByLabel("Country", { exact: true }).selectOption("DE");
  await form.getByRole("button", { name: "Save" }).click();

  // The new lead opens on its own page.
  await expect(page.getByRole("heading", { level: 1 })).toHaveText(company);
  await expect(page.getByTestId("lead-details")).toContainText("New");
  await page.getByRole("button", { name: "Mark contacted" }).click();
  await expect(page.getByTestId("lead-details")).toContainText("Contacted");

  // Plan a follow-up; it appears on the timeline as an open task.
  const activity = page.getByTestId("activity-form");
  await activity.getByLabel("Type", { exact: true }).selectOption("task");
  await activity.getByLabel("Subject", { exact: true }).fill("Send hotel options");
  await activity.getByLabel("Due", { exact: true }).fill(`${isoDay(2)}T09:00`);
  await activity.getByRole("button", { name: "Add task" }).click();
  await expect(page.getByTestId("timeline-list")).toContainText("Send hotel options");

  await page.getByRole("button", { name: "Convert to client" }).click();
  const convert = page.getByTestId("convert-form");
  await convert.getByLabel("Estimated value", { exact: true }).fill("48000");
  await convert.getByLabel("Rooms", { exact: true }).fill("40");
  await convert.getByLabel("Nights", { exact: true }).fill("4");
  await convert.getByRole("button", { name: "Convert to client" }).click();

  // Conversion lands on the new deal.
  await expect(page.getByRole("heading", { level: 1 })).toHaveText(company);
  const details = page.getByTestId("deal-details");
  await expect(details).toContainText("$48,000");
  await expect(details).toContainText("Anna Weber");
  await expect(details).toContainText("160 room nights");

  const track = page.getByTestId("stage-track");
  await track.getByRole("button", { name: "Negotiation" }).click();
  await expect(page.getByRole("status")).toContainText("Deal moved to Negotiation");

  await track.getByRole("button", { name: "Lost" }).click();
  await page.getByLabel("Why was it lost?").fill("Chose another agency");
  await page.getByRole("button", { name: "Save" }).click();
  await expect(details).toContainText("Chose another agency");

  await track.getByRole("button", { name: "Won" }).click();
  await expect(page.getByRole("status")).toContainText("Deal moved to Won");
  await expect(details).not.toContainText("Chose another agency");

  // The client record now holds the contact and the deal.
  await details.getByRole("link", { name: company }).click();
  await expect(page.getByTestId("contacts")).toContainText("Anna Weber");
  await expect(page.getByTestId("company-deals")).toContainText("Won");
});

test("a sales executive sees only their own leads and deals", async ({ browser, request }) => {
  const token = await apiToken(request, owner.email, owner.password);
  const auth = { authorization: `Bearer ${token}` };
  const hidden = await request.post("/api/v1/leads", { data: { company_name: `Owner Only ${runId}` }, headers: auth });
  expect(hidden.status()).toBe(201);
  const hiddenId = (await hidden.json()).id as string;

  const email = uniqueEmail("own.scope");
  await createUser(request, token, { email, full_name: "Own Scope Exec", password: "sales-password-123", department: "sales", roles: ["sales_executive"] });
  const page = await browser.newPage();
  await signIn(page, email, "sales-password-123");
  await ensureEnglish(page);
  await page.goto("/leads");
  await expect(page.getByTestId("leads-table")).not.toContainText(`Owner Only ${runId}`);
  await page.goto(`/leads/${hiddenId}`);
  await expect(page.getByRole("alert")).toContainText("does not exist or is outside your access");

  // The dashboard shows their sales sections at their own scope.
  await page.goto("/");
  await expect(page.getByTestId("card-pipeline")).toContainText("Showing: Own records");
  await expect(page.getByTestId("card-tasks")).toBeVisible();
  await page.close();
});

test("the pipeline board is laid out right to left in Arabic", async ({ page }) => {
  await signIn(page, owner.email, owner.password);
  await ensureEnglish(page);
  await page.getByTestId("language-toggle").click();
  await expect(page.locator("html")).toHaveAttribute("dir", "rtl");
  await page.goto("/pipeline");
  await expect(page.getByRole("heading", { level: 1 })).toHaveText("مسار المبيعات");
  const board = page.getByTestId("pipeline-board");
  const first = await board.getByTestId("column-prospecting").boundingBox();
  const second = await board.getByTestId("column-proposal").boundingBox();
  expect(first && second && first.x > second.x).toBeTruthy();
  await page.getByTestId("language-toggle").click();
  await expect(page.locator("html")).toHaveAttribute("dir", "ltr");
});
