import { Link } from "react-router-dom";
import { useTranslation } from "react-i18next";
import type { RoomBlock } from "../../api/hotels";
import { Badge, useLang } from "../../components/ui";
import { formatDate, formatDateRange, formatMoney, formatNumber } from "../../i18n/format";
import { BlockStatusBadge, PickupBar, Stars } from "./shared";

// Room blocks with their pickup. Cost columns appear only for people who may see cost.
export function BlocksTable({
  blocks,
  showHotel = true,
  showEvent = true,
  seesCost,
  onEdit,
}: {
  blocks: RoomBlock[];
  showHotel?: boolean;
  showEvent?: boolean;
  seesCost: boolean;
  onEdit?: (block: RoomBlock) => void;
}) {
  const { t } = useTranslation();
  const lng = useLang();
  if (blocks.length === 0) return <p className="muted">{t("hotels.no_blocks")}</p>;
  return (
    <div className="table-wrap">
      <table className="table" data-testid="blocks-table">
        <thead>
          <tr>
            {showHotel && <th scope="col">{t("hotels.hotel")}</th>}
            {showEvent && <th scope="col">{t("hotels.event")}</th>}
            <th scope="col">{t("hotels.room_type")}</th>
            <th scope="col">{t("hotels.stay")}</th>
            <th scope="col">{t("hotels.pickup")}</th>
            <th scope="col">{seesCost ? t("hotels.net_rate") : t("hotels.list_rate")}</th>
            <th scope="col">{t("hotels.release_date")}</th>
            {seesCost && <th scope="col">{t("hotels.exposure")}</th>}
            {onEdit && <th scope="col"><span className="visually-hidden">{t("common.actions")}</span></th>}
          </tr>
        </thead>
        <tbody>
          {blocks.map((b) => {
            const releaseSoon = b.status === "contracted" && b.days_to_release !== null && b.days_to_release >= 0 && b.days_to_release <= 30 && b.at_risk > 0;
            return (
              <tr key={b.id}>
                {showHotel && (
                  <td>
                    <Link className="cell-primary" to={`/hotels/${b.hotel.id}`}>
                      {b.hotel.name}
                    </Link>{" "}
                    <Stars count={b.hotel.stars} />
                    {b.distance_km && <div className="muted small">{t("hotels.km_from_venue", { km: Number(b.distance_km) })}</div>}
                  </td>
                )}
                {showEvent && (
                  <td>
                    <bdi>{b.event.name}</bdi>
                    <div className="muted small">{formatDate(b.event.start_date, lng)}</div>
                  </td>
                )}
                <td>
                  {b.room_type}
                  <div>
                    <BlockStatusBadge status={b.status} />
                    {b.breakfast && <span className="muted small"> · {t("hotels.with_breakfast")}</span>}
                  </div>
                </td>
                <td>
                  <bdi>{formatDateRange(b.check_in, b.check_out, lng)}</bdi>
                  <div className="muted small">{t("hotels.nights_count", { count: b.nights })}</div>
                </td>
                <td className="pickup-cell">
                  <PickupBar block={b} lng={lng} />
                </td>
                <td>
                  {seesCost ? formatMoney(b.net_rate, b.currency, lng) : formatMoney(b.list_rate, b.currency, lng)}
                  {seesCost && <div className="muted small">{t("hotels.list_rate_short", { rate: formatMoney(b.list_rate, b.currency, lng) })}</div>}
                </td>
                <td>
                  {b.release_date ? formatDate(b.release_date, lng) : "—"}
                  {releaseSoon && (
                    <div>
                      <Badge tone="warn">{t("hotels.release_in", { count: b.days_to_release ?? 0 })}</Badge>
                    </div>
                  )}
                </td>
                {seesCost && (
                  <td>
                    {b.at_risk > 0 ? (
                      <>
                        <span className="text-warn">{formatMoney(b.exposure, b.currency, lng)}</span>
                        <div className="muted small">{t("hotels.rooms_at_risk", { count: b.at_risk, n: formatNumber(b.at_risk, lng) })}</div>
                      </>
                    ) : (
                      "—"
                    )}
                  </td>
                )}
                {onEdit && (
                  <td>
                    <button type="button" className="button button-small" onClick={() => onEdit(b)} aria-label={t("hotels.edit_block_named", { name: b.room_type })}>
                      {t("common.edit")}
                    </button>
                  </td>
                )}
              </tr>
            );
          })}
        </tbody>
      </table>
    </div>
  );
}
