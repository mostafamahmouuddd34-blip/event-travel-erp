import { Link, useParams } from "react-router-dom";
import { useQuery } from "@tanstack/react-query";
import { useTranslation } from "react-i18next";
import { bookingsApi, roomsOf } from "../../api/bookings";
import { ErrorMessage, useLang } from "../../components/ui";
import { countryName, formatDate } from "../../i18n/format";
import { Stars } from "../hotels/shared";

// Hotel vouchers: one page per room the hotel has confirmed, with the guests in it, for the
// guests to show at check-in. Rooms still waiting for the hotel get no voucher.
export function VouchersPage() {
  const { id = "" } = useParams();
  const { t } = useTranslation();
  const lng = useLang();
  const booking = useQuery({ queryKey: ["bookings", "detail", id], queryFn: () => bookingsApi.get(id) });
  if (booking.isPending) return <p role="status">{t("common.loading")}</p>;
  if (booking.error) return <ErrorMessage error={booking.error} />;
  const b = booking.data;
  const guests = b.guests ?? [];
  const vouchers = (b.rooms ?? [])
    .filter((r) => r.confirmation_no && r.rooms > 0)
    .flatMap((r) => roomsOf(r, guests).filter((x) => x.guests.length > 0).map((x) => ({ room: r, ...x })));
  const waiting = (b.rooms ?? []).filter((r) => !r.confirmation_no && r.rooms > 0).length;

  return (
    <div className="vouchers-page">
      <div className="page-header no-print">
        <div>
          <p className="breadcrumb">
            <Link to={`/bookings/${b.id}`}>← {t("bookings.booking")} {b.label}</Link>
          </p>
          <h1>{t("bookings.vouchers_title", { label: b.label })}</h1>
          <p className="muted">{t("bookings.vouchers_count", { count: vouchers.length })}</p>
        </div>
        <button type="button" className="button button-primary" onClick={() => window.print()} disabled={vouchers.length === 0}>
          {t("bookings.print_vouchers")}
        </button>
      </div>
      {waiting > 0 && <p className="alert alert-warn no-print">{t("bookings.vouchers_waiting", { count: waiting })}</p>}
      {vouchers.length === 0 && <p className="muted">{t("bookings.no_vouchers")}</p>}
      <div className="vouchers" data-testid="vouchers">
        {vouchers.map(({ room, no, guests: inRoom }) => {
          const block = room.room_block;
          const hotel = block.hotel;
          const arrival = inRoom[0].arrival ?? block.check_in;
          const departure = inRoom[0].departure ?? block.check_out;
          const nights = Math.round((Date.parse(departure) - Date.parse(arrival)) / 86_400_000);
          return (
            <article key={`${room.id}-${no}`} className="voucher" aria-label={t("bookings.voucher_for", { name: inRoom.map((g) => g.full_name).join(", ") })}>
              <header className="voucher-head">
                <div>
                  <span className="voucher-brand">{t("app.name")}</span>
                  <h2>{t("bookings.hotel_voucher")}</h2>
                </div>
                <div className="voucher-ref">
                  <span className="muted small">{t("bookings.confirmation_no")}</span>
                  <strong dir="ltr">{room.confirmation_no}</strong>
                  <span className="muted small">
                    {b.label} · {t("bookings.room_n", { no })}
                  </span>
                </div>
              </header>
              <section className="voucher-hotel">
                <h3>
                  {hotel.name} <Stars count={hotel.stars} />
                </h3>
                <p className="muted">
                  {[hotel.address, hotel.city, countryName(hotel.country, lng)].filter(Boolean).join(", ")}
                  {hotel.phone && (
                    <>
                      {" · "}
                      <bdi dir="ltr">{hotel.phone}</bdi>
                    </>
                  )}
                </p>
              </section>
              <dl className="voucher-facts">
                <div>
                  <dt>{t("bookings.guests")}</dt>
                  <dd>
                    {inRoom.map((g) => (
                      <div key={g.id}>
                        <bdi>{g.full_name}</bdi>
                      </div>
                    ))}
                  </dd>
                </div>
                <div>
                  <dt>{t("bookings.room_type")}</dt>
                  <dd>
                    {block.room_type}
                    {block.breakfast && <div className="small">{t("hotels.with_breakfast")}</div>}
                  </dd>
                </div>
                <div>
                  <dt>{t("bookings.arrival")}</dt>
                  <dd>{formatDate(arrival, lng)}</dd>
                </div>
                <div>
                  <dt>{t("bookings.departure")}</dt>
                  <dd>
                    {formatDate(departure, lng)}
                    <div className="small muted">{t("hotels.nights_count", { count: nights })}</div>
                  </dd>
                </div>
                <div>
                  <dt>{t("bookings.booked_by")}</dt>
                  <dd>
                    {b.opportunity.company.name}
                    {b.opportunity.event && <div className="small muted"><bdi>{b.opportunity.event.name}</bdi></div>}
                  </dd>
                </div>
              </dl>
              {inRoom.some((g) => g.requests) && (
                <p className="voucher-note">
                  <strong>{t("bookings.requests")}:</strong> {inRoom.map((g) => g.requests).filter(Boolean).join(" · ")}
                </p>
              )}
              <footer className="voucher-foot small muted">{t("bookings.voucher_foot")}</footer>
            </article>
          );
        })}
      </div>
    </div>
  );
}
