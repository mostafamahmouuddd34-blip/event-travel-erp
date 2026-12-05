// Small pieces shared by the booking screens and the dashboard.
import { useTranslation } from "react-i18next";
import type { BookingStatus, PaymentStatus } from "../../api/bookings";
import { Badge } from "../../components/ui";
import { formatDate } from "../../i18n/format";
import type { Locale } from "../../api/types";

export function BookingStatusBadge({ status }: { status: BookingStatus }) {
  const { t } = useTranslation();
  const tone =
    status === "confirmed" || status === "completed" ? "good" : status === "processing" ? "scope" : status === "pending" ? "warn" : "neutral";
  return <Badge tone={tone}>{t(`bookings.status.${status}`)}</Badge>;
}

export function PaymentBadge({ status }: { status: PaymentStatus }) {
  const { t } = useTranslation();
  const tone = status === "paid" ? "good" : status === "deposit" ? "scope" : status === "unpaid" ? "warn" : "neutral";
  return <Badge tone={tone}>{t(`bookings.payment.${status}`)}</Badge>;
}

// Still with the booking team: pending (waiting to be picked up) or processing.
export const isOpen = (status: BookingStatus) => status === "pending" || status === "processing";

// Whole days from today to a YYYY-MM-DD date, in the viewer's own calendar.
export function daysUntil(date: string, today = new Date()): number {
  const [y, m, d] = date.split("-").map(Number);
  const target = Date.UTC(y, m - 1, d);
  const now = Date.UTC(today.getFullYear(), today.getMonth(), today.getDate());
  return Math.round((target - now) / 86_400_000);
}

// The date the hotel needs names by, flagged when it is close or past.
export function DueDate({ date, done, lng }: { date: string | null; done?: boolean; lng: Locale }) {
  const { t } = useTranslation();
  if (!date) return <span className="muted">—</span>;
  const days = daysUntil(date);
  const label = formatDate(date, lng);
  if (done) return <span>{label}</span>;
  if (days < 0) return <span className="text-warn">{t("bookings.due_late", { date: label })}</span>;
  if (days <= 7) return <span className="text-warn">{t("bookings.due_soon", { date: label })}</span>;
  return <span>{label}</span>;
}

// "12 of 40" with a thin bar, for rooms confirmed by the hotel or rooms with names.
export function Progress({ done, total, label }: { done: number; total: number; label: string }) {
  const pct = total > 0 ? Math.min(100, Math.round((done / total) * 100)) : 100;
  return (
    <div className="progress" title={label}>
      <div className="progress-track" role="img" aria-label={label}>
        <span className={`progress-fill ${pct === 100 ? "is-done" : ""}`} style={{ inlineSize: `${pct}%` }} />
      </div>
      <span className="small muted">{label}</span>
    </div>
  );
}
