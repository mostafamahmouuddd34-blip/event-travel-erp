import { useState } from "react";
import { keepPreviousData, useQuery, useQueryClient } from "@tanstack/react-query";
import { useTranslation } from "react-i18next";
import { blocksApi, BLOCK_STATUSES, type RoomBlock } from "../../api/hotels";
import { eventsApi } from "../../api/sales";
import { useAuth } from "../../auth/AuthProvider";
import { can } from "../../auth/permissions";
import { Card, Dialog, ErrorMessage, Notice, PageHeader, Stat, useLang } from "../../components/ui";
import { formatDate, formatNumber, formatTotals } from "../../i18n/format";
import { BlocksTable } from "./BlocksTable";
import { RoomBlockForm } from "./RoomBlockForm";

// Every room block across hotels: what is contracted, sold, held, and what is at risk of an
// attrition penalty if nothing more sells.
export function InventoryPage() {
  const { t } = useTranslation();
  const lng = useLang();
  const { me } = useAuth();
  const queryClient = useQueryClient();
  const seesCost = can(me, "pricing.cost.read");
  const canWrite = can(me, "hotels.write") && seesCost;
  const canCreate = can(me, "hotels.create") && seesCost;
  const [eventId, setEventId] = useState("");
  const [status, setStatus] = useState("");
  const [adding, setAdding] = useState(false);
  const [editBlock, setEditBlock] = useState<RoomBlock | null>(null);
  const [notice, setNotice] = useState<string | null>(null);

  const events = useQuery({ queryKey: ["events", "for-blocks"], queryFn: () => eventsApi.list({ upcoming: 1, status: "approved" }) });
  const blocks = useQuery({
    queryKey: ["room-blocks", { eventId, status }],
    queryFn: () => blocksApi.list({ event_id: eventId, status, upcoming: 1 }),
    placeholderData: keepPreviousData,
  });

  const rows = blocks.data ?? [];
  const contracted = rows.filter((b) => b.status === "contracted");
  const sum = (f: (b: RoomBlock) => number) => contracted.reduce((n, b) => n + f(b), 0);
  const exposure: Record<string, string> = {};
  if (seesCost) {
    for (const b of contracted) {
      if (b.exposure) exposure[b.currency] = (Number(exposure[b.currency] ?? 0) + Number(b.exposure)).toFixed(2);
    }
  }

  return (
    <div>
      <PageHeader
        title={t("inventory.title")}
        subtitle={t("inventory.subtitle")}
        action={
          canCreate && (
            <button type="button" className="button button-primary" onClick={() => setAdding(true)}>
              {t("hotels.add_block")}
            </button>
          )
        }
      />
      {notice && <Notice>{notice}</Notice>}
      <Card testId="inventory-totals">
        <div className="stats">
          <Stat label={t("inventory.contracted")} value={formatNumber(sum((b) => b.rooms), lng)} />
          <Stat label={t("inventory.sold")} value={formatNumber(sum((b) => b.sold), lng)} tone="good" />
          <Stat label={t("inventory.held")} value={formatNumber(sum((b) => b.held), lng)} />
          <Stat label={t("inventory.at_risk")} value={formatNumber(sum((b) => b.at_risk), lng)} tone={sum((b) => b.at_risk) > 0 ? "warn" : undefined} />
          {seesCost && <Stat wide label={t("inventory.exposure")} value={formatTotals(exposure, lng)} tone={Object.keys(exposure).length ? "warn" : undefined} />}
        </div>
        <p className="muted small">{t("inventory.explain")}</p>
      </Card>
      <Card>
        <div className="toolbar">
          <select aria-label={t("hotels.event")} value={eventId} onChange={(e) => setEventId(e.target.value)}>
            <option value="">{t("inventory.all_events")}</option>
            {events.data?.map((ev) => (
              <option key={ev.id} value={ev.id}>
                {ev.name} · {formatDate(ev.start_date, lng)}
              </option>
            ))}
          </select>
          <select aria-label={t("common.status")} value={status} onChange={(e) => setStatus(e.target.value)}>
            <option value="">{t("inventory.all_statuses")}</option>
            {BLOCK_STATUSES.map((s) => (
              <option key={s} value={s}>
                {t(`hotels.block_status.${s}`)}
              </option>
            ))}
          </select>
          <span className="muted small toolbar-count">{t("inventory.count", { count: rows.length })}</span>
        </div>
        <ErrorMessage error={blocks.error} />
        {blocks.isPending ? <p role="status">{t("common.loading")}</p> : <BlocksTable blocks={rows} seesCost={seesCost} onEdit={canWrite ? setEditBlock : undefined} />}
      </Card>

      <Dialog open={adding || editBlock !== null} title={editBlock ? t("hotels.edit_block") : t("hotels.add_block")} onClose={() => { setAdding(false); setEditBlock(null); }}>
        {(adding || editBlock) && (
          <RoomBlockForm
            block={editBlock}
            eventId={editBlock ? undefined : eventId || undefined}
            onCancel={() => {
              setAdding(false);
              setEditBlock(null);
            }}
            onDone={async () => {
              setNotice(editBlock ? t("hotels.block_saved") : t("hotels.block_added"));
              setAdding(false);
              setEditBlock(null);
              await queryClient.invalidateQueries({ queryKey: ["room-blocks"] });
            }}
          />
        )}
      </Dialog>
    </div>
  );
}
