import { useState, type FormEvent } from "react";
import { Link, useNavigate, useParams } from "react-router-dom";
import { useMutation, useQuery, useQueryClient } from "@tanstack/react-query";
import { useTranslation } from "react-i18next";
import { leadsApi, type Lead, type LeadStatus } from "../../api/sales";
import { useAuth } from "../../auth/AuthProvider";
import { can } from "../../auth/permissions";
import { Badge, Card, Dialog, ErrorMessage, Notice, PageHeader, useLang } from "../../components/ui";
import { intOrNull, SelectInput, TextInput } from "../../components/inputs";
import { countryName, formatDate, formatDateTime } from "../../i18n/format";
import { Timeline } from "../activities/Timeline";
import { CURRENCIES, LeadStatusBadge, useAssignees } from "../sales/shared";
import { LeadForm } from "./LeadForm";

const NEXT: Partial<Record<LeadStatus, LeadStatus[]>> = {
  new: ["contacted", "qualified"],
  contacted: ["qualified", "new"],
  qualified: ["contacted"],
  disqualified: ["new"],
};

export function LeadDetailPage() {
  const { id = "" } = useParams();
  const { t } = useTranslation();
  const lng = useLang();
  const { me } = useAuth();
  const queryClient = useQueryClient();
  const navigate = useNavigate();
  const lead = useQuery({ queryKey: ["leads", "detail", id], queryFn: () => leadsApi.get(id) });

  const [editing, setEditing] = useState(false);
  const [disqualifying, setDisqualifying] = useState(false);
  const [converting, setConverting] = useState(false);
  const [notice, setNotice] = useState<string | null>(null);

  const canWrite = can(me, "leads.write");
  const canAssign = can(me, "leads.assign");
  const canConvert = canWrite && can(me, "crm.create") && can(me, "pipeline.create");
  const assignees = useAssignees("leads", canAssign);

  const refresh = async (saved: Lead) => {
    queryClient.setQueryData(["leads", "detail", id], saved);
    await queryClient.invalidateQueries({ queryKey: ["leads"] });
    await queryClient.invalidateQueries({ queryKey: ["dashboard"] });
  };

  const setStatus = useMutation({
    mutationFn: (input: { status: LeadStatus; disqualify_reason?: string }) => leadsApi.update(id, input),
    onSuccess: async (saved) => {
      setNotice(t("leads.status_now", { status: t(`sales.lead_status.${saved.status}`) }));
      setDisqualifying(false);
      await refresh(saved);
    },
  });

  const assign = useMutation({
    mutationFn: (ownerId: string | null) => leadsApi.assign(id, ownerId),
    onSuccess: async (saved) => {
      setNotice(saved.owner ? t("leads.assigned_to", { name: saved.owner.full_name }) : t("leads.returned_to_pool"));
      await refresh(saved);
    },
  });

  if (lead.isPending) return <p role="status">{t("common.loading")}</p>;
  if (lead.error) return <ErrorMessage error={lead.error} />;
  const l = lead.data;
  const closed = l.status === "converted";

  return (
    <div>
      <p className="breadcrumb">
        <Link to="/leads">← {t("leads.title")}</Link>
      </p>
      <PageHeader
        title={l.company_name}
        subtitle={[l.event?.name, l.country && countryName(l.country, lng), l.industry].filter(Boolean).join(" · ")}
        action={
          <div className="action-row">
            {canWrite && !closed && (
              <button type="button" className="button" onClick={() => setEditing(true)}>
                {t("common.edit")}
              </button>
            )}
            {canConvert && !closed && l.status !== "disqualified" && (
              <button type="button" className="button button-primary" onClick={() => setConverting(true)}>
                {t("leads.convert")}
              </button>
            )}
          </div>
        }
      />
      {notice && <Notice>{notice}</Notice>}
      <ErrorMessage error={setStatus.error ?? assign.error} />

      <div className="grid detail-grid">
        <div className="grid">
          <Card title={t("leads.details")} testId="lead-details">
            <dl className="facts">
              <dt>{t("common.status")}</dt>
              <dd>
                <LeadStatusBadge status={l.status} />
                {l.disqualify_reason && <span className="muted small"> {l.disqualify_reason}</span>}
              </dd>
              <dt>{t("leads.contact_name")}</dt>
              <dd>
                {l.contact_name ?? "—"}
                {l.contact_title && <span className="muted"> · {l.contact_title}</span>}
              </dd>
              <dt>{t("common.email")}</dt>
              <dd dir="ltr" className="ltr-value">{l.contact_email ? <a href={`mailto:${l.contact_email}`}>{l.contact_email}</a> : "—"}</dd>
              <dt>{t("common.phone")}</dt>
              <dd dir="ltr" className="ltr-value">{l.contact_phone ? <a href={`tel:${l.contact_phone}`}>{l.contact_phone}</a> : "—"}</dd>
              <dt>{t("common.website")}</dt>
              <dd dir="ltr" className="ltr-value">{l.website ? <a href={l.website} target="_blank" rel="noreferrer noopener">{l.website.replace(/^https?:\/\//, "")}</a> : "—"}</dd>
              <dt>{t("leads.event")}</dt>
              <dd>{l.event ? <><bdi>{l.event.name}</bdi> · <bdi>{formatDate(l.event.start_date, lng)}</bdi></> : "—"}</dd>
              <dt>{t("leads.source")}</dt>
              <dd>{t(`sales.sources.${l.source}`)}</dd>
              <dt>{t("leads.added_by")}</dt>
              <dd>
                {l.created_by.full_name} · {formatDateTime(l.created_at, lng)}
              </dd>
            </dl>
            {l.notes && <p className="notes">{l.notes}</p>}
          </Card>
          <Timeline entityType="lead" entityId={l.id} canWrite={canWrite && !closed} />
        </div>

        <div className="grid">
          <Card title={t("leads.owner")} testId="lead-owner">
            <p>{l.owner ? l.owner.full_name : <Badge tone="warn">{t("leads.pool")}</Badge>}</p>
            {canAssign && !closed && (
              <SelectInput
                label={t("leads.assign_to")}
                value={l.owner?.id ?? ""}
                onChange={(v) => assign.mutate(v === "" ? null : v)}
              >
                <option value="">{t("leads.pool")}</option>
                {assignees.data?.map((a) => (
                  <option key={a.id} value={a.id}>
                    {a.full_name}
                  </option>
                ))}
              </SelectInput>
            )}
          </Card>

          {canWrite && !closed && (
            <Card title={t("leads.progress")}>
              <div className="action-row wrap">
                {(NEXT[l.status] ?? []).map((s) => (
                  <button key={s} type="button" className="button button-small" disabled={setStatus.isPending} onClick={() => setStatus.mutate({ status: s })}>
                    {t(`leads.mark.${s}`)}
                  </button>
                ))}
                {l.status !== "disqualified" && (
                  <button type="button" className="button button-small button-ghost" onClick={() => setDisqualifying(true)}>
                    {t("leads.mark.disqualified")}
                  </button>
                )}
              </div>
            </Card>
          )}

          {closed && (
            <Card title={t("leads.converted_title")}>
              <p className="muted">{t("leads.converted_on", { when: formatDateTime(l.converted_at, lng) })}</p>
              <div className="action-row wrap">
                {l.company_id && can(me, "crm.read") && <Link className="button button-small" to={`/companies/${l.company_id}`}>{t("leads.open_company")}</Link>}
                {l.opportunity_id && can(me, "pipeline.read") && <Link className="button button-small" to={`/pipeline/${l.opportunity_id}`}>{t("leads.open_deal")}</Link>}
              </div>
            </Card>
          )}
        </div>
      </div>

      <Dialog open={editing} title={t("leads.edit_title")} onClose={() => setEditing(false)}>
        {editing && (
          <LeadForm
            lead={l}
            onCancel={() => setEditing(false)}
            onDone={async (saved) => {
              setEditing(false);
              setNotice(t("leads.saved"));
              await refresh(saved);
            }}
          />
        )}
      </Dialog>

      <Dialog open={disqualifying} title={t("leads.disqualify_title")} onClose={() => setDisqualifying(false)}>
        {disqualifying && (
          <ReasonForm
            label={t("leads.disqualify_reason")}
            busy={setStatus.isPending}
            error={setStatus.error}
            onCancel={() => setDisqualifying(false)}
            onSubmit={(reason) => setStatus.mutate({ status: "disqualified", disqualify_reason: reason })}
          />
        )}
      </Dialog>

      <Dialog open={converting} title={t("leads.convert_title", { name: l.company_name })} onClose={() => setConverting(false)}>
        {converting && (
          <ConvertForm
            lead={l}
            onCancel={() => setConverting(false)}
            onDone={async (oppId) => {
              setConverting(false);
              await queryClient.invalidateQueries();
              navigate(`/pipeline/${oppId}`);
            }}
          />
        )}
      </Dialog>
    </div>
  );
}

export function ReasonForm({
  label,
  busy,
  error,
  onSubmit,
  onCancel,
}: {
  label: string;
  busy: boolean;
  error: unknown;
  onSubmit: (reason: string) => void;
  onCancel: () => void;
}) {
  const { t } = useTranslation();
  const [reason, setReason] = useState("");
  return (
    <form
      className="form"
      onSubmit={(e) => {
        e.preventDefault();
        onSubmit(reason.trim());
      }}
    >
      <ErrorMessage error={error} />
      <TextInput label={label} value={reason} onChange={setReason} required maxLength={300} />
      <div className="form-actions">
        <button type="button" className="button" onClick={onCancel}>
          {t("common.cancel")}
        </button>
        <button type="submit" className="button button-primary" disabled={busy}>
          {t("common.save")}
        </button>
      </div>
    </form>
  );
}

// Conversion creates (or reuses) the client company and contact and opens the deal in one
// step on the server, so nothing is left half done.
function ConvertForm({ lead, onDone, onCancel }: { lead: Lead; onDone: (opportunityId: string) => void; onCancel: () => void }) {
  const { t } = useTranslation();
  const [value, setValue] = useState("");
  const [currency, setCurrency] = useState("USD");
  const [rooms, setRooms] = useState("");
  const [nights, setNights] = useState("");
  const [close, setClose] = useState("");
  const convert = useMutation({
    mutationFn: () =>
      leadsApi.convert(lead.id, {
        estimated_value: value.trim() || null,
        currency,
        rooms: intOrNull(rooms),
        nights: intOrNull(nights),
        expected_close: close || null,
      }),
    onSuccess: (result) => onDone(result.opportunity.id),
  });

  function submit(e: FormEvent) {
    e.preventDefault();
    convert.mutate();
  }

  return (
    <form className="form" onSubmit={submit} data-testid="convert-form">
      <p className="muted">{t("leads.convert_hint")}</p>
      <ErrorMessage error={convert.error} />
      <div className="form-grid">
        <TextInput label={t("pipeline.value")} type="number" min="0" step="0.01" value={value} onChange={setValue} ltr />
        <SelectInput label={t("pipeline.currency")} value={currency} onChange={setCurrency}>
          {CURRENCIES.map((c) => (
            <option key={c} value={c}>
              {c}
            </option>
          ))}
        </SelectInput>
        <TextInput label={t("pipeline.rooms")} type="number" min="0" value={rooms} onChange={setRooms} />
        <TextInput label={t("pipeline.nights")} type="number" min="0" value={nights} onChange={setNights} />
        <TextInput label={t("pipeline.expected_close")} type="date" value={close} onChange={setClose} />
      </div>
      <div className="form-actions">
        <button type="button" className="button" onClick={onCancel}>
          {t("common.cancel")}
        </button>
        <button type="submit" className="button button-primary" disabled={convert.isPending}>
          {t("leads.convert")}
        </button>
      </div>
    </form>
  );
}
