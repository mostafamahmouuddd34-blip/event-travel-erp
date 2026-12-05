import { expect, test } from "@playwright/test";
import { apiToken, createUser, ensureEnglish, owner, signIn, uniqueEmail } from "./helpers";

test("wrong password shows a clear error and stays on sign-in", async ({ page }) => {
  await page.goto("/");
  await expect(page).toHaveURL(/\/login$/);
  await page.getByLabel(/^(Email or username|البريد الإلكتروني أو اسم المستخدم)$/).fill(owner.email);
  await page.getByLabel(/^(Password|كلمة المرور)$/).fill("definitely-wrong-password");
  await page.getByRole("button", { name: /^(Sign in|دخول)$/ }).click();
  await expect(page.getByRole("alert")).toContainText(/incorrect|غير صحيحة/);
  await expect(page).toHaveURL(/\/login$/);
});

test("owner signs in and sees the organisation dashboard", async ({ page }) => {
  await signIn(page, owner.email, owner.password);
  await ensureEnglish(page);
  await expect(page.getByRole("heading", { level: 1 })).toContainText("Welcome");
  await expect(page.getByTestId("card-people")).toContainText("Showing: Everyone");
  await expect(page.getByTestId("card-security")).toBeVisible();
  await expect(page.getByTestId("card-recent-activity")).toBeVisible();
  for (const item of ["Staff", "Roles and permissions", "Audit log"]) {
    await expect(page.getByRole("navigation").getByRole("link", { name: item })).toBeVisible();
  }
});

test("a sales executive gets a limited dashboard and menu", async ({ page, request }) => {
  const token = await apiToken(request, owner.email, owner.password);
  const email = uniqueEmail("exec");
  await createUser(request, token, {
    email, full_name: "E2E Executive", password: "e2e-password-123", department: "sales", roles: ["sales_executive"], locale: "en",
  });

  await signIn(page, email, "e2e-password-123");
  await expect(page.getByTestId("card-access")).toContainText("Own records");
  await expect(page.getByTestId("card-people")).toHaveCount(0);
  await expect(page.getByTestId("card-security")).toHaveCount(0);
  await expect(page.getByRole("navigation").getByRole("link", { name: "Staff" })).toHaveCount(0);

  await page.goto("/audit");
  await expect(page.getByRole("alert")).toContainText("No access");
});

test("Arabic switches the layout to right-to-left and is remembered on the profile", async ({ page, request }) => {
  const token = await apiToken(request, owner.email, owner.password);
  const email = uniqueEmail("lang");
  await createUser(request, token, { email, full_name: "Lang Tester", password: "e2e-password-123", roles: [], locale: "en" });

  await signIn(page, email, "e2e-password-123");
  await expect(page.locator("html")).toHaveAttribute("dir", "ltr");
  await page.getByTestId("language-toggle").click();
  await expect(page.locator("html")).toHaveAttribute("dir", "rtl");
  await expect(page.getByRole("link", { name: "لوحة التحكم" })).toBeVisible();

  // A fresh browser (no local preference) follows the saved profile language.
  await page.context().clearCookies();
  await page.evaluate(() => localStorage.clear());
  await page.reload();
  await expect(page.locator("html")).toHaveAttribute("dir", "rtl");
});

test("signing out ends the session on the server", async ({ page }) => {
  await signIn(page, owner.email, owner.password);
  const token = await page.evaluate(() => sessionStorage.getItem("erp.token"));
  await page.getByRole("button", { name: /^(Sign out|تسجيل الخروج)$/ }).click();
  await expect(page).toHaveURL(/\/login$/);
  const res = await page.request.get("/api/v1/auth/me", { headers: { authorization: `Bearer ${token}` } });
  expect(res.status()).toBe(401);
});
