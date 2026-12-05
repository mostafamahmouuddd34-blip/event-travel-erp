import { expect, test } from "@playwright/test";
import { apiToken, createUser, ensureEnglish, owner, signIn, uniqueEmail } from "./helpers";

test("owner adds a staff member who can then sign in", async ({ page, browser }) => {
  const email = uniqueEmail("new.hire");
  await signIn(page, owner.email, owner.password);
  await ensureEnglish(page);
  await page.getByRole("link", { name: "Staff" }).click();
  await page.getByRole("button", { name: "Add staff member" }).click();

  const form = page.getByTestId("user-form");
  await form.getByLabel("Name", { exact: true }).fill("هدى منصور");
  await form.getByLabel("Email", { exact: true }).fill(email);
  await form.getByLabel("Department", { exact: true }).selectOption("hotels");
  await form.getByLabel("Initial password", { exact: true }).fill("first-password-123");
  await form.getByLabel("Sourcing Officer", { exact: true }).check();
  await form.getByRole("button", { name: "Save" }).click();

  await expect(page.getByRole("status")).toContainText("Account created for هدى منصور");
  const row = page.getByTestId("users-table").getByRole("row").filter({ hasText: email });
  await expect(row).toContainText("Sourcing Officer");
  await expect(row).toContainText("Hotel Sourcing");

  const other = await browser.newPage();
  await signIn(other, email, "first-password-123");
  await expect(other.getByTestId("card-roles")).toContainText(/Sourcing Officer|مسؤول التعاقد/);
  await other.close();
});

test("validation errors from the server are shown in the form", async ({ page }) => {
  await signIn(page, owner.email, owner.password);
  await ensureEnglish(page);
  await page.goto("/staff");
  await page.getByRole("button", { name: "Add staff member" }).click();
  const form = page.getByTestId("user-form");
  await form.getByLabel("Name", { exact: true }).fill("Short Password");
  await form.getByLabel("Email", { exact: true }).fill(uniqueEmail("short"));
  await form.getByLabel("Initial password", { exact: true }).evaluate((el: HTMLInputElement) => el.removeAttribute("minlength"));
  await form.getByLabel("Initial password", { exact: true }).fill("short");
  await form.getByRole("button", { name: "Save" }).click();
  await expect(form.getByRole("alert")).toContainText("at least 12 characters");
});

test("deactivating a person signs them out everywhere", async ({ page, browser, request }) => {
  const token = await apiToken(request, owner.email, owner.password);
  const email = uniqueEmail("leaver");
  const name = `Leaving Person ${Date.now()}`;
  await createUser(request, token, { email, full_name: name, password: "e2e-password-123", roles: ["operations_agent"], locale: "en" });

  const theirs = await browser.newPage();
  await signIn(theirs, email, "e2e-password-123");

  await signIn(page, owner.email, owner.password);
  await ensureEnglish(page);
  await page.goto("/staff");
  await page.getByRole("button", { name: `Edit ${name}` }).click();
  await page.getByTestId("user-form").getByLabel(/Account active/).uncheck();
  await page.getByTestId("user-form").getByRole("button", { name: "Save" }).click();
  await expect(page.getByRole("status")).toContainText(`Changes saved for ${name}`);

  await theirs.reload();
  await expect(theirs).toHaveURL(/\/login$/);
  await theirs.close();
});

test("the audit log records the change with before and after values", async ({ page, request }) => {
  const token = await apiToken(request, owner.email, owner.password);
  const email = uniqueEmail("audited");
  const { id } = await createUser(request, token, { email, full_name: "Before Name", password: "e2e-password-123", roles: [], locale: "en" });
  await request.patch(`/api/v1/users/${id}`, { data: { full_name: "After Name" }, headers: { authorization: `Bearer ${token}` } });

  await signIn(page, owner.email, owner.password);
  await ensureEnglish(page);
  await page.goto("/audit");
  await page.getByLabel("Record ID", { exact: true }).fill(id);
  await page.getByRole("button", { name: "Apply" }).click();
  const updateRow = page.getByTestId("audit-table").getByRole("row", { name: /Updated staff account/ });
  await updateRow.getByRole("button", { name: "Show details" }).click();
  await expect(page.locator(".details-row")).toContainText("Before Name");
  await expect(page.locator(".details-row")).toContainText("After Name");
});

test("the roles page shows the permission matrix", async ({ page }) => {
  await signIn(page, owner.email, owner.password);
  await ensureEnglish(page);
  await page.goto("/roles");
  const matrix = page.getByTestId("roles-matrix");
  await expect(matrix.getByRole("columnheader", { name: "Booking Agent" })).toBeVisible();
  await expect(matrix.getByRole("columnheader", { name: "Administrator" })).toBeVisible();
  await expect(matrix.getByRole("row", { name: /View supplier cost and margins/ })).toBeVisible();
});

test("a user changes their own password", async ({ page, request }) => {
  const token = await apiToken(request, owner.email, owner.password);
  const email = uniqueEmail("pw");
  await createUser(request, token, { email, full_name: "Password Changer", password: "old-password-123", roles: [], locale: "en" });

  await signIn(page, email, "old-password-123");
  await page.getByRole("link", { name: "My account" }).click();
  await page.getByLabel("Current password", { exact: true }).fill("old-password-123");
  await page.getByLabel("New password", { exact: true }).fill("brand-new-password-456");
  await page.getByLabel("Repeat new password", { exact: true }).fill("brand-new-password-456");
  await page.getByRole("button", { name: "Change password" }).click();
  await expect(page.getByRole("status")).toContainText("Password changed");

  await page.getByRole("button", { name: "Sign out" }).click();
  await signIn(page, email, "brand-new-password-456");
});
