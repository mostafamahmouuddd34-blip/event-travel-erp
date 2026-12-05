import { useState } from "react";
import { Link, useParams } from "react-router-dom";
import { useMutation, useQuery, useQueryClient } from "@tanstack/react-query";
import { useTranslation } from "react-i18next";
import { pipelineApi, STAGES, type Opportunity, type Stage } from "../../api/sales";
import { useAuth } from "../../auth/AuthProvider";
import { can } from "../../auth/permissions";
import { Card, Dialog, ErrorMessage, Notice, PageHeader, useLang } from "../../components/ui";
import { formatDate, formatDateTime, formatMoney } from "../../i18n/format";
import { Timeline } from "../activities/Timeline";
import { ReasonForm } from "../leads/LeadDetailPage";
import { StageBadge } from "../sales/shared";
import { OpportunityForm } from "./OpportunityForm";
import { DealQuotes } from "../quotes/DealQuotes";

export function OpportunityDetailPage() {
  const { id = "" } = useParams();
  const { t } = useTranslation();
  const lng = useLang();
  const { me } = useAuth();
  const queryClient = useQueryClient();
  const key = ["opportunities", "detail", id];
  const deal = useQuery({ queryKey: key, queryFn: () => pipelineApi.get(id) });
  const [editing, setEditing] = useState(false);
  const [losing, setLosing] = useState(false);
  const [notice, setNotice] = useState<string | null>(null);
  const canWrite = can(me, "pipeline.write");

  const refresh = async (saved: Opportunity) => {
    queryClient.setQueryData(key, saved);
    await queryClient.invalidateQueries({ queryKey: ["opportunities"] });
    await queryClient.invalidateQueries({ queryKey: ["pipeline-summary"] });
    await queryClient.invalidateQueries({ queryKey: ["dashboard"] });
  };

  const move = useMutation({
    mutationFn: (input: { stage: Stage; lost_reason?: string }) => pipelineApi.update(id, input),
    onSuccess: async (saved) => {
      setLosing(false);
      setNotice(t("pipeline.moved", { stage: t(`sales.stages.${saved.stage}`) }));
      await refresh(saved);
    },
  });

  if (deal.isPending) return <p role="status">{t("common.loading")}</p>;
  if (deal.error) return <ErrorMessage error={deal.error} />;
  const d = deal.data;
  const total = d.rooms && d.nights ? d.rooms * d.nights : null;

  return (
    <div>
      <p className="breadcrumb">
        <Link to="/pipeline">← {t("pipeline.title")}</Link>
      </p>
      <PageHeader
        title={d.title}
        subtitle={`${d.company.name} · ${formatMoney(d.estimated_value, d.currency, lng)}`}
        action={
          canWrite && (
            <button type="button" className="button" onClick={() => setEditing(true)}>
              {t("common.edit")}
            </button>
          )
        }
      />
      {notice && <Notice>{notice}</Notice>}
      <ErrorMessage error={move.error} />

      {canWrite && (
        <ol className="stage-track" aria-label={t("pipeline.stage")} data-testid="stage-track">
          {STAGES.map((stage) => (
            <li key={stage}>
              <button
                type="button"
                className={`stage-step stage-${stage} ${d.stage === stage ? "is-current" : ""}`}
                aria-current={d.stage === stage ? "step" : undefined}
                disabled={move.isPending || d.stage === stage}
                onClick={() => (stage === "lost" ? setLosing(true) : move.mutate({ stage }))}
              >
                {t(`sales.stages.${stage}`)}
              </button>
            </li>
          ))}
        </ol>
      )}

      {can(me, "packages.read") && <DealQuotes deal={d} />}

      <div className="grid detail-grid">
        <Timeline entityType="opportunity" entityId={d.id} canWrite={canWrite} />
        <Card title={t("pipeline.details")} testId="deal-details">
          <dl className="facts">
            <dt>{t("pipeline.stage")}</dt>
            <dd>
              <StageBadge stage={d.stage} />
              {d.closed_at && <span className="muted small"> {formatDateTime(d.closed_at, lng)}</span>}
            </dd>
            {d.lost_reason && (
              <>
                <dt>{t("pipeline.lost_reason")}</dt>
                <dd>{d.lost_reason}</dd>
              </>
            )}
            <dt>{t("pipeline.company")}</dt>
            <dd>{can(me, "crm.read") ? <Link to={`/companies/${d.company.id}`}>{d.company.name}</Link> : d.company.name}</dd>
            <dt>{t("pipeline.contact")}</dt>
            <dd>
              {d.contact ? d.contact.full_name : "—"}
              {d.contact?.email && (
                <div className="small" dir="ltr">
                  <a href={`mailto:${d.contact.email}`}>{d.contact.email}</a>
                </div>
              )}
            </dd>
            <dt>{t("pipeline.event")}</dt>
            <dd>{d.event ? <><bdi>{d.event.name}</bdi> · <bdi>{formatDate(d.event.start_date, lng)}</bdi></> : "—"}</dd>
            <dt>{t("pipeline.value")}</dt>
            <dd>{formatMoney(d.estimated_value, d.currency, lng)}</dd>
            <dt>{t("pipeline.rooms_nights")}</dt>
            <dd>
              {d.rooms ?? "—"} × {d.nights ?? "—"}
              {total !== null && <span className="muted"> = {t("pipeline.room_nights", { count: total })}</span>}
            </dd>
            <dt>{t("pipeline.expected_close")}</dt>
            <dd>{formatDate(d.expected_close, lng)}</dd>
            <dt>{t("pipeline.owner")}</dt>
            <dd>{d.owner.full_name}</dd>
            {d.lead_id && can(me, "leads.read") && (
              <>
                <dt>{t("pipeline.from_lead")}</dt>
                <dd>
                  <Link to={`/leads/${d.lead_id}`}>{t("pipeline.view_lead")}</Link>
                </dd>
              </>
            )}
          </dl>
          {d.notes && <p className="notes">{d.notes}</p>}
        </Card>
      </div>

      <Dialog open={editing} title={t("pipeline.edit_title")} onClose={() => setEditing(false)}>
        {editing && (
          <OpportunityForm
            opportunity={d}
            onCancel={() => setEditing(false)}
            onDone={async (saved) => {
              setEditing(false);
              setNotice(t("pipeline.saved"));
              await refresh(saved);
            }}
          />
        )}
      </Dialog>
      <Dialog open={losing} title={t("pipeline.lost_title")} onClose={() => setLosing(false)}>
        {losing && (
          <ReasonForm
            label={t("pipeline.lost_reason")}
            busy={move.isPending}
            error={move.error}
            onCancel={() => setLosing(false)}
            onSubmit={(reason) => move.mutate({ stage: "lost", lost_reason: reason })}
          />
        )}
      </Dialog>
    </div>
  );
}
