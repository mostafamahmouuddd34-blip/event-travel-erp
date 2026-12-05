import { useState } from "react";
import { Link } from "react-router-dom";
import { keepPreviousData, useMutation, useQuery, useQueryClient } from "@tanstack/react-query";
import { useTranslation } from "react-i18next";
import { eventsApi, type EventStatus, type TradeEvent } from "../../api/sales";
import { useAuth } from "../../auth/AuthProvider";
import { can } from "../../auth/permissions";
import { Card, Dialog, ErrorMessage, Notice, PageHeader, useLang } from "../../components/ui";
import { countryName, formatDateRange, formatNumber } from "../../i18n/format";
import { EventStatusBadge } from "../sales/shared";
import { EventForm } from "./EventForm";

export function EventsPage() {
  const { t } = useTranslation();
  const lng = useLang();
  const { me } = useAuth();
  const queryClient = useQueryClient();
  const canWrite = can(me, "events.write");
  const canCreate = can(me, "events.create");
  const canApprove = can(me, "events.approve");

  const [search, setSearch] = useState("");
  const [status, setStatus] = useState("");
  const [upcoming, setUpcoming] = useState(true);
  const [editing, setEditing] = useState<TradeEvent | "new" | null>(null);
  const [notice, setNotice] = useState<string | null>(null);

  const events = useQuery({
    queryKey: ["events", { search, status, upcoming }],
    queryFn: () => eventsApi.list({ q: search, status, upcoming: upcoming ? 1 : undefined }),
    placeholderData: keepPreviousData,
  });

  const changeStatus = useMutation({
    mutationFn: ({ id, next }: { id: string; next: EventStatus }) => eventsApi.setStatus(id, next),
    onSuccess: async (saved) => {
      setNotice(t(`events.status_changed.${saved.status}`, { name: saved.name }));
      await queryClient.invalidateQueries({ queryKey: ["events"] });
      await queryClient.invalidateQueries({ queryKey: ["dashboard"] });
    },
  });

  return (
    <div>
      <PageHeader
        title={t("events.title")}
        subtitle={t("events.subtitle")}
        action={
          canCreate && (
            <button type="button" className="button button-primary" onClick={() => setEditing("new")}>
              {t("events.add")}
            </button>
          )
        }
      />
      {notice && <Notice>{notice}</Notice>}
      <ErrorMessage error={changeStatus.error} />

      <Card>
        <div className="toolbar">
          <input
            type="search"
            placeholder={t("events.search_placeholder")}
            aria-label={t("common.search")}
            value={search}
            onChange={(e) => setSearch(e.target.value)}
          />
          {(canWrite || canApprove) && (
            <select aria-label={t("common.status")} value={status} onChange={(e) => setStatus(e.target.value)}>
              <option value="">{t("common.status")}: {t("common.all")}</option>
              {(["draft", "approved", "archived"] as const).map((s) => (
                <option key={s} value={s}>
                  {t(`sales.event_status.${s}`)}
                </option>
              ))}
            </select>
          )}
          <label className="checkbox inline-check">
            <input type="checkbox" checked={upcoming} onChange={(e) => setUpcoming(e.target.checked)} />
            {t("events.upcoming_only")}
          </label>
          <span className="muted small toolbar-count">{t("events.count", { count: events.data?.length ?? 0 })}</span>
        </div>

        <ErrorMessage error={events.error} />
        {events.isPending ? (
          <p role="status">{t("common.loading")}</p>
        ) : (
          <div className="table-wrap">
            <table className="table" data-testid="events-table">
              <thead>
                <tr>
                  <th scope="col">{t("events.name")}</th>
                  <th scope="col">{t("events.dates")}</th>
                  <th scope="col">{t("events.location")}</th>
                  <th scope="col">{t("events.size")}</th>
                  <th scope="col">{t("nav.leads")}</th>
                  <th scope="col">{t("common.status")}</th>
                  {(canWrite || canApprove) && <th scope="col"><span className="visually-hidden">{t("common.actions")}</span></th>}
                </tr>
              </thead>
              <tbody>
                {events.data?.map((ev) => (
                  <tr key={ev.id}>
                    <td>
                      <div className="cell-primary">{ev.name}</div>
                      <div className="muted small">{[ev.industry, ev.organizer].filter(Boolean).join(" · ")}</div>
                      {ev.website && (
                        <a className="small" href={ev.website} target="_blank" rel="noreferrer noopener" dir="ltr">
                          {ev.website.replace(/^https?:\/\//, "")}
                        </a>
                      )}
                    </td>
                    <td className="nowrap">{formatDateRange(ev.start_date, ev.end_date, lng)}</td>
                    <td>
                      {ev.city}, {countryName(ev.country, lng)}
                      {ev.venue && <div className="muted small">{ev.venue}</div>}
                    </td>
                    <td className="muted small">
                      {ev.expected_visitors != null && <div>{t("events.visitors", { count: ev.expected_visitors, value: formatNumber(ev.expected_visitors, lng) })}</div>}
                      {ev.expected_exhibitors != null && <div>{t("events.exhibitors", { count: ev.expected_exhibitors, value: formatNumber(ev.expected_exhibitors, lng) })}</div>}
                    </td>
                    <td>
                      {can(me, "leads.read") ? <Link to={`/leads?event_id=${ev.id}`}>{formatNumber(ev.lead_count, lng)}</Link> : formatNumber(ev.lead_count, lng)}
                    </td>
                    <td>
                      <EventStatusBadge status={ev.status} />
                      {ev.approved_by && ev.status === "approved" && (
                        <div className="muted small">{t("events.approved_by", { name: ev.approved_by.full_name })}</div>
                      )}
                    </td>
                    {(canWrite || canApprove) && (
                      <td className="cell-actions">
                        <div className="action-row">
                          {canWrite && (
                            <button type="button" className="button button-small" onClick={() => setEditing(ev)} aria-label={`${t("common.edit")} ${ev.name}`}>
                              {t("common.edit")}
                            </button>
                          )}
                          {canApprove && ev.status === "draft" && (
                            <button
                              type="button"
                              className="button button-small button-primary"
                              disabled={changeStatus.isPending}
                              onClick={() => changeStatus.mutate({ id: ev.id, next: "approved" })}
                              aria-label={`${t("events.approve")} ${ev.name}`}
                            >
                              {t("events.approve")}
                            </button>
                          )}
                          {canWrite && ev.status !== "archived" && (
                            <button
                              type="button"
                              className="button button-small"
                              disabled={changeStatus.isPending}
                              onClick={() => changeStatus.mutate({ id: ev.id, next: "archived" })}
                            >
                              {t("events.archive")}
                            </button>
                          )}
                          {canApprove && ev.status !== "draft" && (
                            <button
                              type="button"
                              className="button button-small button-ghost"
                              disabled={changeStatus.isPending}
                              onClick={() => changeStatus.mutate({ id: ev.id, next: "draft" })}
                            >
                              {t("events.to_draft")}
                            </button>
                          )}
                        </div>
                      </td>
                    )}
                  </tr>
                ))}
              </tbody>
            </table>
            {events.data?.length === 0 && <p className="muted empty-row">{t("events.empty")}</p>}
          </div>
        )}
        {!canWrite && !canApprove && <p className="muted small">{t("events.approved_only")}</p>}
      </Card>

      <Dialog
        open={editing !== null}
        title={editing === "new" ? t("events.create_title") : t("events.edit_title")}
        onClose={() => setEditing(null)}
      >
        {editing !== null && (
          <EventForm
            event={editing === "new" ? null : editing}
            onCancel={() => setEditing(null)}
            onDone={(saved) => {
              setNotice(t(editing === "new" ? "events.created" : "events.updated", { name: saved.name }));
              setEditing(null);
            }}
          />
        )}
      </Dialog>
    </div>
  );
}
