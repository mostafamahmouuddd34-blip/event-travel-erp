import { useMemo, useState } from "react";
import { Link, useNavigate } from "react-router-dom";
import { keepPreviousData, useMutation, useQuery, useQueryClient } from "@tanstack/react-query";
import { useTranslation } from "react-i18next";
import { OPEN_STAGES, pipelineApi, STAGES, type Opportunity, type Stage } from "../../api/sales";
import { useAuth } from "../../auth/AuthProvider";
import { can } from "../../auth/permissions";
import { Card, Dialog, ErrorMessage, PageHeader, Stat, useLang } from "../../components/ui";
import { formatDate, formatMoney, formatTotals } from "../../i18n/format";
import { ReasonForm } from "../leads/LeadDetailPage";
import { OpportunityForm } from "./OpportunityForm";

// Sums exact decimal strings per currency in cents, so totals never drift.
export function totalsByCurrency(deals: Opportunity[]): Record<string, string> {
  const cents: Record<string, bigint> = {};
  for (const d of deals) {
    const [whole, frac = ""] = d.estimated_value.split(".");
    const value = BigInt(whole) * 100n + BigInt((frac + "00").slice(0, 2));
    cents[d.currency] = (cents[d.currency] ?? 0n) + value;
  }
  return Object.fromEntries(
    Object.entries(cents).map(([cur, c]) => [cur, `${c / 100n}.${String(c % 100n).padStart(2, "0")}`]),
  );
}

export function PipelinePage() {
  const { t } = useTranslation();
  const lng = useLang();
  const { me } = useAuth();
  const navigate = useNavigate();
  const queryClient = useQueryClient();
  const canWrite = can(me, "pipeline.write");
  const canCreate = can(me, "pipeline.create");
  const [mine, setMine] = useState(false);
  const [search, setSearch] = useState("");
  const [showClosed, setShowClosed] = useState(false);
  const [creating, setCreating] = useState(false);
  const [losing, setLosing] = useState<Opportunity | null>(null);

  const deals = useQuery({
    queryKey: ["opportunities", { mine, search, showClosed }],
    queryFn: () => pipelineApi.list({ owner: mine ? "me" : "", q: search, open: showClosed ? undefined : 1 }),
    placeholderData: keepPreviousData,
  });
  const summary = useQuery({
    queryKey: ["pipeline-summary", { mine }],
    queryFn: () => pipelineApi.summary({ owner: mine ? "me" : "" }),
  });

  const move = useMutation({
    mutationFn: ({ id, stage, lost_reason }: { id: string; stage: Stage; lost_reason?: string }) =>
      pipelineApi.update(id, { stage, lost_reason }),
    onSuccess: async () => {
      setLosing(null);
      await queryClient.invalidateQueries({ queryKey: ["opportunities"] });
      await queryClient.invalidateQueries({ queryKey: ["pipeline-summary"] });
      await queryClient.invalidateQueries({ queryKey: ["dashboard"] });
    },
  });

  const columns: Stage[] = showClosed ? [...STAGES] : OPEN_STAGES;
  const byStage = useMemo(() => {
    const map = new Map<Stage, Opportunity[]>(STAGES.map((s) => [s, []]));
    for (const d of deals.data ?? []) map.get(d.stage)?.push(d);
    return map;
  }, [deals.data]);

  const changeStage = (deal: Opportunity, stage: Stage) => {
    if (stage === "lost") setLosing(deal);
    else move.mutate({ id: deal.id, stage });
  };

  const s = summary.data?.stages;
  const openTotals = totalsByCurrency((deals.data ?? []).filter((d) => OPEN_STAGES.includes(d.stage)));

  return (
    <div>
      <PageHeader
        title={t("pipeline.title")}
        subtitle={t("pipeline.subtitle")}
        action={
          canCreate && (
            <button type="button" className="button button-primary" onClick={() => setCreating(true)}>
              {t("pipeline.add")}
            </button>
          )
        }
      />

      {s && (
        <div className="stats" data-testid="pipeline-stats">
          <Stat label={t("pipeline.open_deals")} value={s.prospecting.count + s.proposal.count + s.negotiation.count} />
          <Stat label={t("pipeline.open_value")} value={formatTotals(openTotals, lng)} />
          <Stat label={t("pipeline.won_recent")} value={s.won.count} tone="good" />
          <Stat label={t("pipeline.lost_recent")} value={s.lost.count} tone={s.lost.count > 0 ? "warn" : undefined} />
        </div>
      )}

      <Card>
        <div className="toolbar">
          <input
            type="search"
            placeholder={t("pipeline.search_placeholder")}
            aria-label={t("common.search")}
            value={search}
            onChange={(e) => setSearch(e.target.value)}
          />
          <label className="checkbox inline-check">
            <input type="checkbox" checked={mine} onChange={(e) => setMine(e.target.checked)} />
            {t("pipeline.mine_only")}
          </label>
          <label className="checkbox inline-check">
            <input type="checkbox" checked={showClosed} onChange={(e) => setShowClosed(e.target.checked)} />
            {t("pipeline.show_closed")}
          </label>
        </div>
        <ErrorMessage error={deals.error ?? move.error} />
        {deals.isPending ? (
          <p role="status">{t("common.loading")}</p>
        ) : (
          <div className="board" data-testid="pipeline-board">
            {columns.map((stage) => {
              const items = byStage.get(stage) ?? [];
              return (
                <section key={stage} className={`board-column board-${stage}`} aria-label={t(`sales.stages.${stage}`)} data-testid={`column-${stage}`}>
                  <header className="board-column-header">
                    <h2>{t(`sales.stages.${stage}`)}</h2>
                    <span className="muted small">
                      {items.length} · {formatTotals(totalsByCurrency(items), lng)}
                    </span>
                  </header>
                  <ul className="board-cards">
                    {items.map((d) => (
                      <li key={d.id} className="deal-card" data-testid="deal-card">
                        <Link to={`/pipeline/${d.id}`} className="deal-title">
                          {d.title}
                        </Link>
                        <div className="muted small">{d.company.name}</div>
                        <div className="deal-meta">
                          <strong>{formatMoney(d.estimated_value, d.currency, lng)}</strong>
                          {d.expected_close && <span className="muted small">{formatDate(d.expected_close, lng)}</span>}
                        </div>
                        <div className="muted small">{d.owner.full_name}</div>
                        {canWrite && (
                          <select
                            className="deal-stage"
                            aria-label={`${t("pipeline.move")} ${d.title}`}
                            value={d.stage}
                            disabled={move.isPending}
                            onChange={(e) => changeStage(d, e.target.value as Stage)}
                          >
                            {STAGES.map((st) => (
                              <option key={st} value={st}>
                                {t(`sales.stages.${st}`)}
                              </option>
                            ))}
                          </select>
                        )}
                      </li>
                    ))}
                  </ul>
                  {items.length === 0 && <p className="muted small board-empty">{t("pipeline.column_empty")}</p>}
                </section>
              );
            })}
          </div>
        )}
      </Card>

      <Dialog open={creating} title={t("pipeline.create_title")} onClose={() => setCreating(false)}>
        {creating && (
          <OpportunityForm
            opportunity={null}
            onCancel={() => setCreating(false)}
            onDone={(saved) => {
              setCreating(false);
              navigate(`/pipeline/${saved.id}`);
            }}
          />
        )}
      </Dialog>
      <Dialog open={losing !== null} title={t("pipeline.lost_title")} onClose={() => setLosing(null)}>
        {losing && (
          <ReasonForm
            label={t("pipeline.lost_reason")}
            busy={move.isPending}
            error={move.error}
            onCancel={() => setLosing(null)}
            onSubmit={(reason) => move.mutate({ id: losing.id, stage: "lost", lost_reason: reason })}
          />
        )}
      </Dialog>
    </div>
  );
}
