// Small pieces shared by the hotel, inventory, pricing and quote screens.
import { useTranslation } from "react-i18next";
import type { BlockStatus, MarginBand, QuoteStatus, RoomBlock } from "../../api/hotels";
import { Badge } from "../../components/ui";
import { countryName, formatNumber } from "../../i18n/format";
import type { Locale } from "../../api/types";

// "Chicago, Illinois, United States": city, state when there is one, and country.
export function hotelPlace(h: { city: string; state?: string | null; country: string }, lng: Locale): string {
  return [h.city, h.state, countryName(h.country, lng)].filter(Boolean).join(", ");
}

export function BlockStatusBadge({ status }: { status: BlockStatus }) {
  const { t } = useTranslation();
  const tone = status === "contracted" ? "good" : status === "tentative" ? "scope" : "neutral";
  return <Badge tone={tone}>{t(`hotels.block_status.${status}`)}</Badge>;
}

export function QuoteStatusBadge({ status }: { status: QuoteStatus }) {
  const { t } = useTranslation();
  const tone =
    status === "accepted" || status === "approved"
      ? "good"
      : status === "pending_approval" || status === "declined"
        ? "warn"
        : status === "sent"
          ? "scope"
          : "neutral";
  return <Badge tone={tone}>{t(`quotes.status.${status}`)}</Badge>;
}

export function MarginBadge({ band }: { band: MarginBand }) {
  const { t } = useTranslation();
  if (band === "none") return null;
  const tone = band === "healthy" ? "good" : band === "low" ? "scope" : "warn";
  return <Badge tone={tone}>{t(`quotes.margin_band.${band}`)}</Badge>;
}

export function Stars({ count }: { count: number | null }) {
  const { t } = useTranslation();
  if (!count) return null;
  return (
    <span className="stars" aria-label={t("hotels.stars_label", { count })} title={t("hotels.stars_label", { count })}>
      {"★".repeat(count)}
    </span>
  );
}

// Sold, held and still-free rooms of a block as one stacked bar, with the attrition line.
export function PickupBar({ block, lng }: { block: RoomBlock; lng: Locale }) {
  const { t } = useTranslation();
  const pct = (n: number) => `${Math.min(100, (n / block.rooms) * 100)}%`;
  const mustSell = 100 - block.attrition_pct;
  return (
    <div className="pickup" data-testid="pickup">
      <div
        className="pickup-track"
        role="img"
        aria-label={t("hotels.pickup_label", { sold: block.sold, held: block.held, rooms: block.rooms })}
      >
        <span className="pickup-sold" style={{ inlineSize: pct(block.sold) }} />
        <span className="pickup-held" style={{ inlineSize: pct(block.held) }} />
        {block.attrition_pct > 0 && <span className="pickup-floor" style={{ insetInlineStart: `${mustSell}%` }} />}
      </div>
      <div className="muted small">
        {t("hotels.pickup_text", {
          sold: formatNumber(block.sold, lng),
          rooms: formatNumber(block.rooms, lng),
          held: formatNumber(block.held, lng),
        })}
      </div>
    </div>
  );
}
