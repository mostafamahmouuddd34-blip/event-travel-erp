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
