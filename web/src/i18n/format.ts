import type { Locale } from "../api/types";

// Arabic text with Western digits keeps emails, IDs and amounts readable side by side.
const intlLocale = (lng: Locale) => (lng === "ar" ? "ar-u-nu-latn" : "en-US");

export function formatDateTime(iso: string | null | undefined, lng: Locale): string {
  if (!iso) return "—";
  return new Intl.DateTimeFormat(intlLocale(lng), { dateStyle: "medium", timeStyle: "short" }).format(
    new Date(iso),
  );
}

export function formatRelative(iso: string | null | undefined, lng: Locale, now = Date.now()): string {
  if (!iso) return "—";
  const seconds = Math.round((new Date(iso).getTime() - now) / 1000);
  const rtf = new Intl.RelativeTimeFormat(intlLocale(lng), { numeric: "auto" });
  const abs = Math.abs(seconds);
  if (abs < 60) return rtf.format(seconds, "second");
  if (abs < 3600) return rtf.format(Math.round(seconds / 60), "minute");
  if (abs < 86400) return rtf.format(Math.round(seconds / 3600), "hour");
  if (abs < 86400 * 30) return rtf.format(Math.round(seconds / 86400), "day");
  return formatDateTime(iso, lng);
}

export function formatNumber(value: number, lng: Locale): string {
  return new Intl.NumberFormat(intlLocale(lng)).format(value);
}

// Calendar dates (YYYY-MM-DD) are shown as written, never shifted by the viewer's time zone.
export function formatDate(date: string | null | undefined, lng: Locale): string {
  if (!date) return "—";
  const [y, m, d] = date.slice(0, 10).split("-").map(Number);
  return new Intl.DateTimeFormat(intlLocale(lng), { dateStyle: "medium", timeZone: "UTC" }).format(
    new Date(Date.UTC(y, m - 1, d)),
  );
}

export function formatDateRange(start: string, end: string, lng: Locale): string {
  return start === end ? formatDate(start, lng) : `${formatDate(start, lng)} – ${formatDate(end, lng)}`;
}

// Amounts arrive as exact decimal strings ("48000.00"); whole amounts are shown without cents.
export function formatMoney(amount: string | null | undefined, currency: string, lng: Locale): string {
  const value = Number(amount ?? 0);
  try {
    return new Intl.NumberFormat(intlLocale(lng), {
      style: "currency",
      currency,
      maximumFractionDigits: Number.isInteger(value) ? 0 : 2,
    }).format(value);
  } catch {
    return `${currency} ${amount ?? "0"}`;
  }
}

// One line for totals kept per currency, e.g. "$48,000 · €12,500".
export function formatTotals(totals: Record<string, string> | undefined, lng: Locale): string {
  const entries = Object.entries(totals ?? {}).filter(([, v]) => Number(v) !== 0);
  if (entries.length === 0) return formatMoney("0", "USD", lng);
  return entries.map(([currency, v]) => formatMoney(v, currency, lng)).join(" · ");
}

export function countryName(code: string | null | undefined, lng: Locale): string {
  if (!code) return "—";
  try {
    return new Intl.DisplayNames([lng], { type: "region" }).of(code) ?? code;
  } catch {
    return code;
  }
}
