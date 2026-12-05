import { useState } from "react";
import { Link } from "react-router-dom";
import { keepPreviousData, useQuery } from "@tanstack/react-query";
import { useTranslation } from "react-i18next";
import { quotesApi, type Quote } from "../../api/hotels";
import { Card, ErrorMessage, PageHeader, useLang } from "../../components/ui";
import { formatMoney, formatRelative } from "../../i18n/format";
import { MarginBadge, QuoteStatusBadge } from "../hotels/shared";

type Tab = "open" | "waiting" | "sent" | "accepted" | "all";
const TABS: Tab[] = ["open", "waiting", "sent", "accepted", "all"];

// All quotes within reach, with a tab for those waiting on an approval the viewer can give.
export function QuotesPage() {
  const { t } = useTranslation();
  const [tab, setTab] = useState<Tab>("open");
  const [search, setSearch] = useState("");
  const status = tab === "waiting" ? "pending_approval" : tab === "sent" ? "sent" : tab === "accepted" ? "accepted" : "";
  const quotes = useQuery({
    queryKey: ["quotes", { status, search }],
    queryFn: () => quotesApi.list({ status, q: search, current: 1 }),
    placeholderData: keepPreviousData,
  });
  let rows = quotes.data ?? [];
  if (tab === "open") rows = rows.filter((q) => ["draft", "pending_approval", "approved"].includes(q.status));
  if (tab === "waiting") rows = rows.filter((q) => q.can_approve);

  return (
    <div>
      <PageHeader title={t("quotes.title")} subtitle={t("quotes.subtitle")} />
      <Card>
        <div className="toolbar">
          <div className="tabs" role="tablist" aria-label={t("quotes.title")}>
            {TABS.map((k) => (
              <button key={k} type="button" role="tab" aria-selected={tab === k} className={`tab ${tab === k ? "is-active" : ""}`} onClick={() => setTab(k)}>
                {t(`quotes.tabs.${k}`)}
              </button>
            ))}
          </div>
          <input type="search" placeholder={t("quotes.search_placeholder")} aria-label={t("common.search")} value={search} onChange={(e) => setSearch(e.target.value)} />
        </div>
        <ErrorMessage error={quotes.error} />
        {quotes.isPending ? <p role="status">{t("common.loading")}</p> : <QuotesTable quotes={rows} showDeal />}
      </Card>
    </div>
  );
}

export function QuotesTable({ quotes, showDeal = false }: { quotes: Quote[]; showDeal?: boolean }) {
  const { t } = useTranslation();
  const lng = useLang();
  if (quotes.length === 0) return <p className="muted">{t("quotes.empty")}</p>;
  return (
    <div className="table-wrap">
      <table className="table" data-testid="quotes-table">
        <thead>
          <tr>
            <th scope="col">{t("quotes.quote")}</th>
            {showDeal && <th scope="col">{t("quotes.client")}</th>}
            <th scope="col">{t("common.status")}</th>
            <th scope="col" className="num">{t("quotes.total")}</th>
            <th scope="col">{t("pipeline.owner")}</th>
            <th scope="col">{t("quotes.updated")}</th>
          </tr>
        </thead>
        <tbody>
          {quotes.map((q) => (
            <tr key={q.id}>
              <td>
                <Link className="cell-primary" to={`/quotes/${q.id}`}>
                  {q.label}
                </Link>
                <div className="muted small">{t("quotes.line_count", { count: q.line_count })}</div>
              </td>
              {showDeal && (
                <td>
                  {q.opportunity.company.name}
                  {q.opportunity.event && <div className="muted small"><bdi>{q.opportunity.event.name}</bdi></div>}
                </td>
              )}
              <td>
                <QuoteStatusBadge status={q.status} /> <MarginBadge band={q.margin_band} />
                {q.can_approve && <div className="small text-warn">{t("quotes.needs_you")}</div>}
                {q.booking_id && (
                  <div className="small">
                    <Link to={`/bookings/${q.booking_id}`}>{t("bookings.deal_booking")}</Link>
                  </div>
                )}
              </td>
              <td className="num">{formatMoney(q.total, q.currency, lng)}</td>
              <td>{q.owner.full_name}</td>
              <td className="muted small">{formatRelative(q.updated_at, lng)}</td>
            </tr>
          ))}
        </tbody>
      </table>
    </div>
  );
}
