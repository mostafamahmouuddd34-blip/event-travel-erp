import { expect, test } from "@playwright/test";
import { apiToken, createUser, ensureEnglish, owner, signIn, uniqueEmail } from "./helpers";

const runId = `${Date.now()}${Math.floor(Math.random() * 1000)}`;

test("an administrator builds a role, hires someone into it, and they sign in with a username", async ({ page, browser, request }) => {
  const token = await apiToken(request, owner.email, owner.password);
  const adminEmail = uniqueEmail("admin");
  await createUser(request, token, {
    email: adminEmail, full_name: "Office Admin", password: "admin-password-123", department: "administration", roles: ["administrator"],
  });
  await signIn(page, adminEmail, "admin-password-123");
  await ensureEnglish(page);

  // A new role: bookings for everyone, view only.
  await page.getByRole("link", { name: "Roles and permissions" }).click();
  await page.getByRole("button", { name: "New role" }).click();
  const roleForm = page.getByTestId("role-form");
  const roleName = `Visa Desk ${runId}`;
  await roleForm.getByLabel("Role name").fill(roleName);
  await roleForm.getByLabel("What this role does").fill("Prepares visa letters for travelling guests");
  await roleForm.getByLabel("Bookings: View bookings and rooming lists").selectOption("all");
  await roleForm.getByLabel("CRM: View companies and contacts").selectOption("all");
  await roleForm.getByRole("button", { name: "Save" }).click();
  await expect(page.getByRole("status")).toContainText(`Role ${roleName} created`);
  await expect(page.getByTestId("roles-list")).toContainText(roleName);

  // A new employee in that role, with a username and job title.
  const email = uniqueEmail("visa");
  const username = `visa.${runId}`;
  await page.getByRole("link", { name: "Staff" }).click();
  await page.getByRole("button", { name: "Add staff member" }).click();
  const form = page.getByTestId("user-form");
  await form.getByLabel("Name", { exact: true }).fill("Rana Visa");
  await form.getByLabel("Email", { exact: true }).fill(email);
  await form.getByLabel("Username", { exact: true }).fill(username);
  await form.getByLabel("Job title", { exact: true }).fill("Visa Coordinator");
  await form.getByLabel("Department", { exact: true }).selectOption("back_office");
  await form.getByLabel("Initial password", { exact: true }).fill("visa-password-123");
  await form.getByLabel(roleName, { exact: true }).check();
  await form.getByRole("button", { name: "Save" }).click();
  await expect(page.getByRole("status")).toContainText("Account created for Rana Visa");
  const row = page.getByTestId("users-table").getByRole("row").filter({ hasText: email });
  await expect(row).toContainText(`@${username}`);
  await expect(row).toContainText("Visa Coordinator");

  const other = await browser.newPage();
  await signIn(other, username, "visa-password-123");
  await expect(other.getByRole("link", { name: "Bookings" })).toBeVisible();
  await expect(other.getByRole("link", { name: "Leads" })).toHaveCount(0);
  await other.close();
});

test("a reset password is temporary: the person chooses their own before anything else", async ({ page, browser, request }) => {
  const token = await apiToken(request, owner.email, owner.password);
  const email = uniqueEmail("forgetful");
  await createUser(request, token, { email, full_name: "Forgetful Fady", password: "old-password-1234", department: "sales", roles: ["sales_executive"] });

  await signIn(page, owner.email, owner.password);
  await ensureEnglish(page);
  await page.goto("/staff");
  await page.getByTestId("users-table").getByRole("row").filter({ hasText: email }).getByRole("button", { name: "Edit Forgetful Fady" }).click();
  await page.getByTestId("user-form").getByRole("button", { name: "Reset password" }).click();
  const temporary = (await page.getByTestId("temporary-password").locator("code").textContent()) ?? "";
  expect(temporary).toHaveLength(16);

  const other = await browser.newPage();
  await other.goto("/login");
  await other.getByLabel("Email or username").fill(email);
  await other.getByLabel("Password").fill(temporary);
  await other.getByRole("button", { name: /^(Sign in|دخول)$/ }).click();
  await expect(other.getByTestId("must-change-password")).toBeVisible();
  await other.goto("/leads");
  await expect(other).toHaveURL(/\/account$/);
  await other.getByLabel("Current password").fill(temporary);
  await other.getByLabel("New password", { exact: true }).fill("my-own-password-123");
  await other.getByLabel("Repeat new password").fill("my-own-password-123");
  await other.getByRole("button", { name: "Change password" }).click();
  await expect(other.getByTestId("must-change-password")).toHaveCount(0);
  await other.goto("/leads");
  await expect(other).toHaveURL(/\/leads$/);
  await other.close();
});
