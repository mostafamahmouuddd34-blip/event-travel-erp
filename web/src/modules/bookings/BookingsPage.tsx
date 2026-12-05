import { useState } from "react";
import { Link } from "react-router-dom";
import { keepPreviousData, useQuery } from "@tanstack/react-query";
import { useTranslation } from "react-i18next";
import { bookingsApi, type Booking } from "../../api/bookings";
import { Card, DemoBadge, ErrorMessage, PageHeader, useLang } from "../../components/ui";
import { formatDateRange } from "../../i18n/format";
import { BookingStatusBadge, DueDate, isOpen, PaymentBadge, Progress } from "./shared";

type Tab = "open" | "pending" | "due" | "mine" | "confirmed" | "all";
const TABS: Tab[] = ["open", "pending", "due", "mine", "confirmed", "all"];

// Every booking within reach: what still needs hotel confirmations or names, and when the
// hotels need the rooming lists.
export function BookingsPage() {
  const { t } = useTranslation();
  const [tab, setTab] = useState<Tab>("open");
  const [search, setSearch] = useState("");
  const query = {
    status: tab === "open" ? "open" : tab === "pending" ? "pending" : tab === "confirmed" ? "confirmed" : "",
    due: tab === "due" ? 1 : undefined,
    assignee: tab === "mine" ? "me" : undefined,
    q: search,
  };
  const bookings = useQuery({
    queryKey: ["bookings", query],
    queryFn: () => bookingsApi.list(query),
    placeholderData: keepPreviousData,
  });

  return (
    <div>
      <PageHeader title={t("bookings.title")} subtitle={t("bookings.subtitle")} />
      <Card>
        <div className="toolbar">
          <div className="tabs" role="tablist" aria-label={t("bookings.title")}>
            {TABS.map((k) => (
              <button key={k} type="button" role="tab" aria-selected={tab === k} className={`tab ${tab === k ? "is-active" : ""}`} onClick={() => setTab(k)}>
                {t(`bookings.tabs.${k}`)}
              </button>
            ))}
          </div>
          <input type="search" placeholder={t("bookings.search_placeholder")} aria-label={t("common.search")} value={search} onChange={(e) => setSearch(e.target.value)} />
        </div>
        <ErrorMessage error={bookings.error} />
        {bookings.isPending ? <p role="status">{t("common.loading")}</p> : <BookingsTable bookings={bookings.data ?? []} />}
      </Card>
    </div>
  );
}

export function BookingsTable({ bookings }: { bookings: Booking[] }) {
  const { t } = useTranslation();
  const lng = useLang();
  if (bookings.length === 0) return <p className="muted">{t("bookings.empty")}</p>;
  return (
    <div className="table-wrap">
      <table className="table" data-testid="bookings-table">
        <thead>
          <tr>
            <th scope="col">{t("bookings.booking")}</th>
            <th scope="col">{t("bookings.stay")}</th>
            <th scope="col">{t("bookings.hotel_confirmed")}</th>
            <th scope="col">{t("bookings.names")}</th>
            <th scope="col">{t("bookings.names_due")}</th>
            <th scope="col">{t("common.status")}</th>
            <th scope="col">{t("bookings.payment_status")}</th>
            <th scope="col">{t("bookings.sales_agent")}</th>
            <th scope="col">{t("bookings.assignee")}</th>
          </tr>
        </thead>
        <tbody>
          {bookings.map((b) => (
            <tr key={b.id}>
              <td>
                <Link className="cell-primary" to={`/bookings/${b.id}`}>
                  {b.label} · {b.opportunity.company.name}
                </Link>
                {b.is_demo && <> <DemoBadge /></>}
                {b.opportunity.event && <div className="muted small"><bdi>{b.opportunity.event.name}</bdi></div>}
              </td>
              <td className="small">{b.check_in && b.check_out ? <bdi>{formatDateRange(b.check_in, b.check_out, lng)}</bdi> : "—"}</td>
              <td>
                <Progress done={b.rooms_confirmed} total={b.rooms_total} label={t("bookings.of_rooms", { done: b.rooms_confirmed, total: b.rooms_total })} />
              </td>
              <td>
                <Progress done={b.rooms_named} total={b.rooms_total} label={t("bookings.of_rooms", { done: b.rooms_named, total: b.rooms_total })} />
              </td>
              <td className="small">
                <DueDate date={b.rooming_due} done={!isOpen(b.status)} lng={lng} />
              </td>
              <td>
                <BookingStatusBadge status={b.status} />
              </td>
              <td>
                <PaymentBadge status={b.payment_status} />
              </td>
              <td className="small">{b.owner.full_name}</td>
              <td className="small">{b.assignee?.full_name ?? <span className="muted">{t("bookings.nobody")}</span>}</td>
            </tr>
          ))}
        </tbody>
      </table>
    </div>
  );
}
