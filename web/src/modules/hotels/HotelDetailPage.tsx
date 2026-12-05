import { useState } from "react";
import { Link, useParams } from "react-router-dom";
import { useQuery, useQueryClient } from "@tanstack/react-query";
import { useTranslation } from "react-i18next";
import { hotelsApi, type RoomBlock } from "../../api/hotels";
import { useAuth } from "../../auth/AuthProvider";
import { can } from "../../auth/permissions";
import { Badge, Card, DemoBadge, Dialog, ErrorMessage, Notice, PageHeader, useLang } from "../../components/ui";
import { BlocksTable } from "./BlocksTable";
import { HotelForm } from "./HotelForm";
import { RoomBlockForm } from "./RoomBlockForm";
import { hotelPlace, Stars } from "./shared";

export function HotelDetailPage() {
  const { id = "" } = useParams();
  const { t } = useTranslation();
  const lng = useLang();
  const { me } = useAuth();
  const queryClient = useQueryClient();
  const hotel = useQuery({ queryKey: ["hotels", "detail", id], queryFn: () => hotelsApi.get(id) });
  const [editing, setEditing] = useState(false);
  const [adding, setAdding] = useState(false);
  const [editBlock, setEditBlock] = useState<RoomBlock | null>(null);
  const [notice, setNotice] = useState<string | null>(null);
  const canWrite = can(me, "hotels.write");
  const canCreate = can(me, "hotels.create");
  const seesCost = can(me, "pricing.cost.read");

  if (hotel.isPending) return <p role="status">{t("common.loading")}</p>;
  if (hotel.error) return <ErrorMessage error={hotel.error} />;
  const h = hotel.data;
  const refresh = () => queryClient.invalidateQueries({ queryKey: ["hotels", "detail", id] });

  return (
    <div>
      <p className="breadcrumb">
        <Link to="/hotels">← {t("hotels.title")}</Link>
      </p>
      <PageHeader
        title={h.name}
        subtitle={hotelPlace(h, lng)}
        action={
          (canWrite || canCreate) && (
            <div className="action-row">
              {canWrite && (
                <button type="button" className="button" onClick={() => setEditing(true)}>
                  {t("common.edit")}
                </button>
              )}
              {canCreate && h.active && (
                <button type="button" className="button button-primary" onClick={() => setAdding(true)}>
                  {t("hotels.add_block")}
                </button>
              )}
            </div>
          )
        }
      />
      {notice && <Notice>{notice}</Notice>}

      <div className="grid detail-grid">
        <Card title={t("hotels.blocks")} testId="hotel-blocks">
          <BlocksTable
            blocks={h.blocks ?? []}
            showHotel={false}
            seesCost={seesCost}
            onEdit={canWrite && seesCost ? setEditBlock : undefined}
          />
        </Card>
        <Card title={t("hotels.details")} testId="hotel-details">
          <dl className="facts">
            <dt>{t("hotels.stars")}</dt>
            <dd>{h.stars ? <Stars count={h.stars} /> : "—"}</dd>
            <dt>{t("common.status")}</dt>
            <dd>{h.active ? <Badge tone="good">{t("common.active")}</Badge> : <Badge>{t("common.inactive")}</Badge>}</dd>
            {h.is_demo && (
              <>
                <dt>{t("demo.label")}</dt>
                <dd>
                  <DemoBadge /> <span className="muted small">{t("demo.hint")}</span>
                </dd>
              </>
            )}
            <dt>{t("hotels.address")}</dt>
            <dd>
              {h.address ?? "—"}
              <div className="muted small">{[hotelPlace(h, lng), h.postal_code].filter(Boolean).join(" ")}</div>
            </dd>
            <dt>{t("hotels.contact_name")}</dt>
            <dd>{h.contact_name ?? "—"}</dd>
            <dt>{t("common.email")}</dt>
            <dd dir="ltr" className="ltr-value">{h.email ? <a href={`mailto:${h.email}`}>{h.email}</a> : "—"}</dd>
            <dt>{t("common.phone")}</dt>
            <dd dir="ltr" className="ltr-value">{h.phone ? <a href={`tel:${h.phone}`}>{h.phone}</a> : "—"}</dd>
            <dt>{t("common.website")}</dt>
            <dd dir="ltr" className="ltr-value">
              {h.website ? (
                <a href={h.website} target="_blank" rel="noreferrer noopener">
                  {h.website.replace(/^https?:\/\//, "")}
                </a>
              ) : (
                "—"
              )}
            </dd>
          </dl>
          {h.notes && <p className="notes">{h.notes}</p>}
        </Card>
      </div>

      <Dialog open={editing} title={t("hotels.edit_title")} onClose={() => setEditing(false)}>
        {editing && (
          <HotelForm
            hotel={h}
            onCancel={() => setEditing(false)}
            onDone={async () => {
              setEditing(false);
              setNotice(t("hotels.saved"));
              await refresh();
            }}
          />
        )}
      </Dialog>
      <Dialog open={adding || editBlock !== null} title={editBlock ? t("hotels.edit_block") : t("hotels.add_block")} onClose={() => { setAdding(false); setEditBlock(null); }}>
        {(adding || editBlock) && (
          <RoomBlockForm
            block={editBlock}
            hotelId={h.id}
            onCancel={() => {
              setAdding(false);
              setEditBlock(null);
            }}
            onDone={async () => {
              setNotice(editBlock ? t("hotels.block_saved") : t("hotels.block_added"));
              setAdding(false);
              setEditBlock(null);
              await refresh();
            }}
          />
        )}
      </Dialog>
    </div>
  );
}
