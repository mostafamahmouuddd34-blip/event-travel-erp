import { useState } from "react";
import { Link, useNavigate, useSearchParams } from "react-router-dom";
import { keepPreviousData, useQuery } from "@tanstack/react-query";
import { useTranslation } from "react-i18next";
import { eventsApi, LEAD_STATUSES, leadsApi } from "../../api/sales";
import { useAuth } from "../../auth/AuthProvider";
import { can } from "../../auth/permissions";
import { Badge, Card, Dialog, ErrorMessage, PageHeader, useLang } from "../../components/ui";
import { countryName, formatRelative } from "../../i18n/format";
import { LeadStatusBadge } from "../sales/shared";
import { LeadForm } from "./LeadForm";

export function LeadsPage() {
  const { t } = useTranslation();
  const lng = useLang();
  const { me } = useAuth();
  const navigate = useNavigate();
  const [params, setParams] = useSearchParams();
  const canCreate = can(me, "leads.create");
  const seesPool = can(me, "leads.read", "team");

  const eventId = params.get("event_id") ?? "";
  const status = params.get("status") ?? "open";
  const owner = params.get("owner") ?? "";
  const [search, setSearch] = useState("");
  const [creating, setCreating] = useState(false);

  const setParam = (key: string, value: string) => {
    const next = new URLSearchParams(params);
    if (value) next.set(key, value);
    else next.delete(key);
    setParams(next, { replace: true });
  };

  const events = useQuery({ queryKey: ["events", "all"], queryFn: () => eventsApi.list() });
  const leads = useQuery({
    queryKey: ["leads", { eventId, status, owner, search }],
    queryFn: () =>
      leadsApi.list({
        event_id: eventId,
        status: status === "open" ? "" : status,
        open: status === "open" ? 1 : undefined,
        owner,
        q: search,
      }),
    placeholderData: keepPreviousData,
  });

  return (
    <div>
      <PageHeader
        title={t("leads.title")}
        subtitle={t("leads.subtitle")}
        action={
          canCreate && (
            <button type="button" className="button button-primary" onClick={() => setCreating(true)}>
              {t("leads.add")}
            </button>
          )
        }
      />
      <Card>
        <div className="toolbar">
          <input
            type="search"
            placeholder={t("leads.search_placeholder")}
            aria-label={t("common.search")}
            value={search}
            onChange={(e) => setSearch(e.target.value)}
          />
          <select aria-label={t("common.status")} value={status} onChange={(e) => setParam("status", e.target.value === "open" ? "" : e.target.value)}>
            <option value="open">{t("leads.open_leads")}</option>
            <option value="">{t("common.status")}: {t("common.all")}</option>
            {LEAD_STATUSES.map((s) => (
              <option key={s} value={s}>
                {t(`sales.lead_status.${s}`)}
              </option>
            ))}
          </select>
          <select aria-label={t("leads.owner")} value={owner} onChange={(e) => setParam("owner", e.target.value)}>
            <option value="">{t("leads.owner")}: {t("common.all")}</option>
            <option value="me">{t("leads.mine")}</option>
            {seesPool && <option value="unassigned">{t("leads.pool")}</option>}
          </select>
          <select aria-label={t("leads.event")} value={eventId} onChange={(e) => setParam("event_id", e.target.value)}>
            <option value="">{t("leads.event")}: {t("common.all")}</option>
            {events.data?.map((ev) => (
              <option key={ev.id} value={ev.id}>
                {ev.name}
              </option>
            ))}
          </select>
          <span className="muted small toolbar-count">{t("leads.count", { count: leads.data?.length ?? 0 })}</span>
        </div>

        <ErrorMessage error={leads.error} />
        {leads.isPending ? (
          <p role="status">{t("common.loading")}</p>
        ) : (
          <div className="table-wrap">
            <table className="table" data-testid="leads-table">
              <thead>
                <tr>
                  <th scope="col">{t("leads.company")}</th>
                  <th scope="col">{t("leads.contact_name")}</th>
                  <th scope="col">{t("leads.event")}</th>
                  <th scope="col">{t("leads.owner")}</th>
                  <th scope="col">{t("common.status")}</th>
                  <th scope="col">{t("leads.next_step")}</th>
                </tr>
              </thead>
              <tbody>
                {leads.data?.map((l) => (
                  <tr key={l.id}>
                    <td>
                      <Link className="cell-primary" to={`/leads/${l.id}`}>
                        {l.company_name}
                      </Link>
                      <div className="muted small">
                        {[l.country && countryName(l.country, lng), l.industry].filter(Boolean).join(" · ")}
                      </div>
                    </td>
                    <td>
                      {l.contact_name ?? "—"}
                      {l.contact_email && (
                        <div className="muted small" dir="ltr">
                          {l.contact_email}
                        </div>
                      )}
                    </td>
                    <td>{l.event?.name ?? "—"}</td>
                    <td>{l.owner ? l.owner.full_name : <Badge tone="warn">{t("leads.pool")}</Badge>}</td>
                    <td>
                      <LeadStatusBadge status={l.status} />
                    </td>
                    <td className="muted small">
                      {l.next_task_due ? t("leads.task_due", { when: formatRelative(l.next_task_due, lng) }) : t("leads.no_task")}
                    </td>
                  </tr>
                ))}
              </tbody>
            </table>
            {leads.data?.length === 0 && <p className="muted empty-row">{t("leads.empty")}</p>}
          </div>
        )}
      </Card>

      <Dialog open={creating} title={t("leads.create_title")} onClose={() => setCreating(false)}>
        {creating && (
          <LeadForm
            lead={null}
            defaultEventId={eventId || undefined}
            onCancel={() => setCreating(false)}
            onDone={(saved) => {
              setCreating(false);
              navigate(`/leads/${saved.id}`);
            }}
          />
        )}
      </Dialog>
    </div>
  );
}
