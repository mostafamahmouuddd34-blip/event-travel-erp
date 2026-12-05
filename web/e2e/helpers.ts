import { expect, type APIRequestContext, type Page } from "@playwright/test";

export const owner = {
  email: process.env.E2E_OWNER_EMAIL ?? "",
  password: process.env.E2E_OWNER_PASSWORD ?? "",
};

export function uniqueEmail(prefix: string) {
  return `${prefix}.${Date.now()}${Math.floor(Math.random() * 1000)}@e2e.test`;
}

export async function signIn(page: Page, email: string, password: string) {
  await page.goto("/login");
  await page.getByLabel(/^(Email or username|البريد الإلكتروني أو اسم المستخدم)$/).fill(email);
  await page.getByLabel(/^(Password|كلمة المرور)$/).fill(password);
  await page.getByRole("button", { name: /^(Sign in|دخول)$/ }).click();
  await expect(page.getByTestId("card-my-activity")).toBeVisible();
}

export async function ensureEnglish(page: Page) {
  if ((await page.locator("html").getAttribute("lang")) === "ar") {
    await page.getByTestId("language-toggle").click();
    await expect(page.locator("html")).toHaveAttribute("lang", "en");
  }
}

// API shortcut for test setup, so each test starts from a known state.
export async function apiToken(request: APIRequestContext, email: string, password: string) {
  const res = await request.post("/api/v1/auth/login", { data: { email, password } });
  expect(res.ok()).toBeTruthy();
  return (await res.json()).token as string;
}

export async function createUser(
  request: APIRequestContext,
  token: string,
  user: { email: string; full_name: string; password: string; department?: string; roles: string[]; locale?: string },
) {
  const res = await request.post("/api/v1/users", { data: user, headers: { authorization: `Bearer ${token}` } });
  expect(res.status()).toBe(201);
  return (await res.json()) as { id: string };
}
