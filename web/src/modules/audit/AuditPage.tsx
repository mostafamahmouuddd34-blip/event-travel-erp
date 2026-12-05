import { Fragment, useState, type FormEvent } from "react";
import { useInfiniteQuery } from "@tanstack/react-query";
import { useTranslation } from "react-i18next";
import { adminApi } from "../../api/endpoints";
import type { AuditEntry } from "../../api/types";
import { Card, ErrorMessage, PageHeader, useLang } from "../../components/ui";
import { formatDateTime } from "../../i18n/format";
import { changedFields } from "./diff";

export function AuditPage() {
  const { t } = useTranslation();
  const lng = useLang();
  const [entityType, setEntityType] = useState("");
  const [entityId, setEntityId] = useState("");
  const [filters, setFilters] = useState({ entity_type: "", entity_id: "" });
  const [open, setOpen] = useState<string | null>(null);

  const audit = useInfiniteQuery({
    queryKey: ["audit", filters],
    queryFn: ({ pageParam }) => adminApi.audit({ ...filters, before_id: pageParam ?? undefined, limit: 50 }),
    initialPageParam: null as string | null,
    getNextPageParam: (last) => last.next_before_id,
  });
  const entries = audit.data?.pages.flatMap((p) => p.data) ?? [];

  function apply(event: FormEvent) {
    event.preventDefault();
    setFilters({ entity_type: entityType, entity_id: entityId.trim() });
  }

  return (
    <div>
      <PageHeader title={t("audit.title")} subtitle={t("audit.subtitle")} />
      <Card>
        <form className="toolbar" onSubmit={apply}>
          <select aria-label={t("audit.entity_type")} value={entityType} onChange={(e) => setEntityType(e.target.value)}>
            <option value="">
              {t("audit.entity_type")}: {t("common.all")}
            </option>
            {["user", "event", "lead", "company", "contact", "opportunity", "hotel", "room_block", "quote", "price_rule", "booking", "role"].map((type) => (
              <option key={type} value={type}>
                {t(`audit.types.${type}`)}
              </option>
            ))}
          </select>
          <input
            aria-label={t("audit.entity_id")}
            placeholder={t("audit.entity_id")}
            dir="ltr"
            value={entityId}
            onChange={(e) => setEntityId(e.target.value)}
          />
          <button type="submit" className="button">
            {t("audit.apply")}
          </button>
          <button
            type="button"
            className="button button-ghost"
            onClick={() => {
              setEntityType("");
              setEntityId("");
              setFilters({ entity_type: "", entity_id: "" });
            }}
          >
            {t("audit.clear")}
          </button>
        </form>

        {audit.error && <ErrorMessage error={audit.error} />}
        {audit.isPending ? (
          <p role="status">{t("common.loading")}</p>
        ) : (
          <div className="table-wrap">
            <table className="table" data-testid="audit-table">
              <thead>
                <tr>
                  <th scope="col">{t("audit.when")}</th>
                  <th scope="col">{t("audit.who")}</th>
                  <th scope="col">{t("audit.action")}</th>
                  <th scope="col">{t("audit.record")}</th>
                  <th scope="col">{t("audit.ip")}</th>
                  <th scope="col">
                    <span className="visually-hidden">{t("audit.details")}</span>
                  </th>
                </tr>
              </thead>
              <tbody>
                {entries.map((entry) => (
                  <Fragment key={entry.id}>
                    <tr className={entry.action === "auth.login_failed" ? "row-warn" : undefined}>
                      <td className="nowrap">{formatDateTime(entry.occurred_at, lng)}</td>
                      <td>{entry.actor.name ?? t("common.system")}</td>
                      <td>{t(`actions.${entry.action}`, { defaultValue: entry.action })}</td>
                      <td>
                        {t(`audit.types.${entry.entity_type}`, { defaultValue: entry.entity_type })}
                        {entry.entity_id && (
                          <div className="muted small mono" dir="ltr">
                            {entry.entity_id.slice(0, 8)}
                          </div>
                        )}
                      </td>
                      <td className="mono small" dir="ltr">
                        {entry.ip ?? "—"}
                      </td>
                      <td className="cell-actions">
                        {(entry.before || entry.after) && (
                          <button
                            type="button"
                            className="button button-small"
                            aria-expanded={open === entry.id}
                            onClick={() => setOpen(open === entry.id ? null : entry.id)}
                          >
                            {open === entry.id ? t("audit.hide_details") : t("audit.show_details")}
                          </button>
                        )}
                      </td>
                    </tr>
                    {open === entry.id && (
                      <tr className="details-row">
                        <td colSpan={6}>
                          <ChangeTable entry={entry} />
                        </td>
                      </tr>
                    )}
                  </Fragment>
                ))}
              </tbody>
            </table>
            {entries.length === 0 && <p className="muted empty-row">{t("audit.empty")}</p>}
          </div>
        )}
        {audit.hasNextPage && (
          <div className="center">
            <button type="button" className="button" disabled={audit.isFetchingNextPage} onClick={() => void audit.fetchNextPage()}>
              {audit.isFetchingNextPage ? t("common.loading") : t("common.load_more")}
            </button>
          </div>
        )}
      </Card>
    </div>
  );
}

function ChangeTable({ entry }: { entry: AuditEntry }) {
  const { t } = useTranslation();
  const rows = changedFields(entry.before, entry.after);
  if (rows.length === 0) return <p className="muted">{t("audit.no_changes")}</p>;
  return (
    <table className="table table-compact">
      <thead>
        <tr>
          <th scope="col">{t("audit.field")}</th>
          <th scope="col">{t("audit.before")}</th>
          <th scope="col">{t("audit.after")}</th>
        </tr>
      </thead>
      <tbody>
        {rows.map((row) => (
          <tr key={row.field}>
            <td className="mono" dir="ltr">
              {row.field}
            </td>
            <td className="diff-before">{row.before}</td>
            <td className="diff-after">{row.after}</td>
          </tr>
        ))}
      </tbody>
    </table>
  );
}
