import { useState, type FormEvent } from "react";
import { Link, useParams } from "react-router-dom";
import { useMutation, useQuery, useQueryClient } from "@tanstack/react-query";
import { useTranslation } from "react-i18next";
import {
  bookingsApi,
  freeRooms,
  PAYMENT_STATUSES,
  roomsOf,
  type Booking,
  type BookingAction,
  type BookingRoom,
  type Guest,
} from "../../api/bookings";
import { useAuth } from "../../auth/AuthProvider";
import { can } from "../../auth/permissions";
import { Badge, Card, DemoBadge, Dialog, ErrorMessage, Notice, PageHeader, useLang } from "../../components/ui";
import { intOrNull, orNull, SelectInput, TextArea, TextInput } from "../../components/inputs";
import { countryName, formatDateRange, formatDateTime, formatMoney } from "../../i18n/format";
import { ReasonForm } from "../leads/LeadDetailPage";
import { CountrySelect, useAssignees } from "../sales/shared";
import { hotelPlace, Stars } from "../hotels/shared";
import { BookingStatusBadge, DueDate, isOpen, PaymentBadge } from "./shared";

type Editing =
  | { kind: "room"; room: BookingRoom }
  | { kind: "guest"; guest: Guest | null; roomId?: string }
  | { kind: "import" }
  | { kind: "details" }
  | { kind: "cancel" }
  | null;

export function BookingDetailPage() {
  const { id = "" } = useParams();
  const { t } = useTranslation();
  const lng = useLang();
  const { me } = useAuth();
  const queryClient = useQueryClient();
  const key = ["bookings", "detail", id];
  const booking = useQuery({ queryKey: key, queryFn: () => bookingsApi.get(id) });
  const [notice, setNotice] = useState<string | null>(null);
  const [editing, setEditing] = useState<Editing>(null);
  // The server checks each of these again; they only decide which buttons to show.
  const canWrite = can(me, "bookings.write");
  const canProcess = can(me, "bookings.approve");
  const canCancel = can(me, "bookings.delete");

  const saved = async (b: Booking, message?: string) => {
    queryClient.setQueryData(["bookings", "detail", b.id], b);
    setEditing(null);
    await queryClient.invalidateQueries({ queryKey: ["bookings"], refetchType: "none" });
    await queryClient.invalidateQueries({ queryKey: ["room-blocks"] });
    await queryClient.invalidateQueries({ queryKey: ["dashboard"] });
    if (message) setNotice(message);
  };
  const act = useMutation({
    mutationFn: ({ action, body }: { action: BookingAction; body?: Record<string, unknown> }) => bookingsApi.act(id, action, body),
    onSuccess: (b, { action }) => saved(b, t(`bookings.done.${action}`, { label: b.label })),
  });
  const removeGuest = useMutation({
    mutationFn: (guestId: string) => bookingsApi.deleteGuest(id, guestId),
    onSuccess: (b) => saved(b, t("bookings.guest_removed")),
  });
  const download = useMutation({ mutationFn: (roomId?: string) => bookingsApi.downloadRoomingList(booking.data!, roomId) });

  if (booking.isPending) return <p role="status">{t("common.loading")}</p>;
  if (booking.error) return <ErrorMessage error={booking.error} />;
  const b = booking.data;
  const rooms = b.rooms ?? [];
  const guests = b.guests ?? [];
  const open = isOpen(b.status) || b.status === "confirmed";
  const editable = open && canWrite;
  const unassigned = guests.filter((g) => !g.booking_room_id);
  const anyConfirmed = rooms.some((r) => r.confirmation_no && r.rooms > 0);
  const button = (action: BookingAction, label: string, primary = false) => (
    <button type="button" className={`button ${primary ? "button-primary" : ""}`} disabled={act.isPending} onClick={() => act.mutate({ action })}>
      {label}
    </button>
  );

  return (
    <div>
      <p className="breadcrumb">
        <Link to="/bookings">← {t("bookings.title")}</Link>
      </p>
      <PageHeader
        title={`${t("bookings.booking")} ${b.label}`}
        subtitle={`${b.opportunity.company.name}${b.opportunity.event ? ` · ${b.opportunity.event.name}` : ""}`}
        action={
          <div className="action-row" data-testid="booking-actions">
            {canProcess && b.status === "pending" && button("start", t("bookings.actions.start"), true)}
            {canProcess && b.status === "processing" && button("confirm", t("bookings.actions.confirm"), true)}
            {canProcess && b.status === "confirmed" && button("reopen", t("bookings.actions.reopen"))}
            {canProcess && b.status === "confirmed" && button("complete", t("bookings.actions.complete"))}
            {anyConfirmed && b.status !== "cancelled" && (
              <Link className="button" to={`/bookings/${b.id}/vouchers`}>
                {t("bookings.vouchers")}
              </Link>
            )}
            {open && canCancel && (
              <button type="button" className="button button-ghost" onClick={() => setEditing({ kind: "cancel" })}>
                {t("bookings.actions.cancel")}
              </button>
            )}
          </div>
        }
      />
      {notice && <Notice>{notice}</Notice>}
      {b.is_demo && (
        <div className="alert alert-demo" role="note">
          <DemoBadge /> {t("demo.booking_notice")}
        </div>
      )}
      <ErrorMessage error={act.error ?? removeGuest.error ?? download.error} />

      <div className="quote-status" data-testid="booking-status">
        <BookingStatusBadge status={b.status} />
        <PaymentBadge status={b.payment_status} />
        {b.rooms_total > 0 && (
          <>
            <Badge tone={b.rooms_confirmed >= b.rooms_total ? "good" : "warn"}>
              {t("bookings.confirmed_badge", { done: b.rooms_confirmed, total: b.rooms_total })}
            </Badge>
            <Badge tone={b.rooms_named >= b.rooms_total ? "good" : "warn"}>
              {t("bookings.named_badge", { done: b.rooms_named, total: b.rooms_total })}
            </Badge>
          </>
        )}
        {b.status === "pending" && <span className="muted small">{t("bookings.pending_hint")}</span>}
        {isOpen(b.status) && b.rooming_due && (
          <span className="small">
            {t("bookings.names_due")}: <DueDate date={b.rooming_due} lng={lng} />
          </span>
        )}
        {b.cancel_reason && <span className="muted small">{t("bookings.cancelled_because", { reason: b.cancel_reason })}</span>}
      </div>

      <div className="grid detail-grid">
        <div className="stack">
          <Card title={t("bookings.hotel_rooms")} testId="booking-rooms">
            {rooms.length === 0 ? (
              <p className="muted">{t("bookings.no_rooms")}</p>
            ) : (
              <ul className="room-sets">
                {rooms.map((r) => (
                  <li key={r.id} className="room-set">
                    <div className="room-set-head">
                      <div>
                        <strong>{r.room_block.hotel.name}</strong> <Stars count={r.room_block.hotel.stars} />
                        {r.room_block.hotel.is_demo && <> <DemoBadge /></>}
                        <div className="muted small">{hotelPlace(r.room_block.hotel, lng)}</div>
                        <div className="muted small">
                          {r.room_block.room_type} · <bdi>{formatDateRange(r.room_block.check_in, r.room_block.check_out, lng)}</bdi>
                          {r.room_block.breakfast && ` · ${t("hotels.with_breakfast")}`}
                        </div>
                      </div>
                      {editable && (
                        <button type="button" className="button button-small" onClick={() => setEditing({ kind: "room", room: r })} aria-label={t("bookings.edit_room", { name: r.room_block.hotel.name })}>
                          {t("common.edit")}
                        </button>
                      )}
                    </div>
                    <dl className="facts compact">
                      <dt>{t("hotels.rooms")}</dt>
                      <dd>
                        {r.rooms === 0 ? t("bookings.all_given_back") : t("bookings.rooms_occupancy", { rooms: r.rooms, occupancy: t(`bookings.occupancy.${r.occupancy}`) })}
                      </dd>
                      <dt>{t("bookings.confirmation_no")}</dt>
                      <dd>
                        {r.confirmation_no ? (
                          <span dir="ltr" className="mono">{r.confirmation_no}</span>
                        ) : (
                          <span className="text-warn">{t("bookings.waiting_for_hotel")}</span>
                        )}
                      </dd>
                      <dt>{t("bookings.names")}</dt>
                      <dd>{t("bookings.of_rooms", { done: r.named_rooms, total: r.rooms })}</dd>
                      <dt>{t("bookings.names_due")}</dt>
                      <dd>
                        <DueDate date={r.rooming_due} done={!isOpen(b.status)} lng={lng} />
                      </dd>
                    </dl>
                  </li>
                ))}
              </ul>
            )}
          </Card>

          <Card
            title={t("bookings.rooming_list")}
            action={
              <div className="action-row">
                {editable && (
                  <>
                    <button type="button" className="button button-small button-primary" onClick={() => setEditing({ kind: "guest", guest: null })}>
                      {t("bookings.add_guest")}
                    </button>
                    <button type="button" className="button button-small" onClick={() => setEditing({ kind: "import" })}>
                      {t("bookings.paste_list")}
                    </button>
                  </>
                )}
                {guests.length > 0 && (
                  <button type="button" className="button button-small button-ghost" disabled={download.isPending} onClick={() => download.mutate(undefined)}>
                    {t("bookings.download_csv")}
                  </button>
                )}
              </div>
            }
            testId="rooming-list"
          >
            {unassigned.length > 0 && (
              <div className="alert alert-warn unassigned" data-testid="unassigned">
                <div>
                  <strong>{t("bookings.unassigned_title", { count: unassigned.length })}</strong>
                  <div className="small">{unassigned.map((g) => g.full_name).join(" · ")}</div>
                </div>
                {editable && rooms.length > 0 && button("assign", t("bookings.actions.assign"), true)}
              </div>
            )}
            {rooms.filter((r) => r.rooms > 0).length === 0 && guests.length === 0 && <p className="muted">{t("bookings.no_guests")}</p>}
            {rooms
              .filter((r) => r.rooms > 0)
              .map((r) => (
                <section key={r.id} className="rooming-set" aria-label={`${r.room_block.hotel.name} · ${r.room_block.room_type}`}>
                  <h3 className="rooming-set-title">
                    {r.room_block.hotel.name} <span className="muted">· {r.room_block.room_type}</span>
                  </h3>
                  <div className="table-wrap">
                    <table className="table rooming-table">
                      <thead>
                        <tr>
                          <th scope="col" className="num">{t("bookings.room")}</th>
                          <th scope="col">{t("bookings.guests")}</th>
                          <th scope="col">{t("bookings.stay")}</th>
                          {editable && <th scope="col"><span className="visually-hidden">{t("common.actions")}</span></th>}
                        </tr>
                      </thead>
                      <tbody>
                        {collapseEmpty(roomsOf(r, guests)).map((row) =>
                          "from" in row ? (
                            <tr key={`empty-${row.from}`} className="is-empty">
                              <td className="num">
                                {row.from}–{row.to}
                              </td>
                              <td colSpan={editable ? 3 : 2}>
                                <span className="muted small">{t("bookings.empty_rooms", { count: row.to - row.from + 1 })}</span>
                                {editable && (
                                  <>
                                    {" "}
                                    <button type="button" className="link-button small" onClick={() => setEditing({ kind: "guest", guest: null, roomId: `${r.id}:${row.from}` })}>
                                      {t("bookings.add_guest")}
                                    </button>
                                  </>
                                )}
                              </td>
                            </tr>
                          ) : (
                          <tr key={row.no} className={row.guests.length === 0 ? "is-empty" : undefined}>
                            <td className="num">{row.no}</td>
                            <td>
                              {row.guests.length === 0 ? (
                                <span className="muted small">{t("bookings.empty_room")}</span>
                              ) : (
                                <ul className="guest-list">
                                  {row.guests.map((g) => (
                                    <li key={g.id}>
                                      <span className="cell-primary"><bdi>{g.full_name}</bdi></span>
                                      {g.nationality && <span className="muted small"> · {countryName(g.nationality, lng)}</span>}
                                      {g.requests && <div className="muted small">{g.requests}</div>}
                                      {editable && (
                                        <span className="guest-actions">
                                          <button type="button" className="link-button" onClick={() => setEditing({ kind: "guest", guest: g })} aria-label={t("bookings.edit_guest", { name: g.full_name })}>
                                            {t("common.edit")}
                                          </button>
                                          <button type="button" className="link-button" disabled={removeGuest.isPending} onClick={() => removeGuest.mutate(g.id)} aria-label={t("bookings.remove_guest", { name: g.full_name })}>
                                            {t("bookings.remove")}
                                          </button>
                                        </span>
                                      )}
                                    </li>
                                  ))}
                                </ul>
                              )}
                            </td>
                            <td className="small">
                              {row.guests.length > 0 && (
                                <bdi>
                                  {formatDateRange(
                                    row.guests[0].arrival ?? r.room_block.check_in,
                                    row.guests[0].departure ?? r.room_block.check_out,
                                    lng,
                                  )}
                                </bdi>
                              )}
                            </td>
                            {editable && (
                              <td>
                                {row.guests.length < r.occupancy && (
                                  <button type="button" className="button button-small button-ghost" onClick={() => setEditing({ kind: "guest", guest: null, roomId: `${r.id}:${row.no}` })} aria-label={t("bookings.add_to_room", { no: row.no })}>
                                    +
                                  </button>
                                )}
                              </td>
                            )}
                          </tr>
                          ),
                        )}
                      </tbody>
                    </table>
                  </div>
                  {guests.some((g) => g.booking_room_id === r.id) && rooms.length > 1 && (
                    <button type="button" className="link-button small" disabled={download.isPending} onClick={() => download.mutate(r.id)}>
                      {t("bookings.download_hotel_csv", { hotel: r.room_block.hotel.name })}
                    </button>
                  )}
                </section>
              ))}
          </Card>
        </div>

        <Card
          title={t("bookings.details")}
          action={editable && <button type="button" className="button button-small" onClick={() => setEditing({ kind: "details" })}>{t("common.edit")}</button>}
          testId="booking-details"
        >
          <dl className="facts">
            <dt>{t("bookings.reference")}</dt>
            <dd className="mono">{b.label}</dd>
            <dt>{t("bookings.payment_status")}</dt>
            <dd>
              <PaymentBadge status={b.payment_status} />{" "}
              <span className="small">
                {t("bookings.paid_of", {
                  paid: formatMoney(b.amount_paid, b.quote.currency, lng),
                  total: formatMoney(b.quote.total, b.quote.currency, lng),
                })}
              </span>
            </dd>
            <dt>{t("bookings.guests_expected")}</dt>
            <dd>
              {b.guests_expected ?? "—"}
              {b.guest_count > 0 && <span className="muted small"> · {t("bookings.guests_named", { count: b.guest_count })}</span>}
            </dd>
            <dt>{t("bookings.stay")}</dt>
            <dd>{b.check_in && b.check_out ? <bdi>{formatDateRange(b.check_in, b.check_out, lng)}</bdi> : "—"}</dd>
            <dt>{t("quotes.client")}</dt>
            <dd>
              <Link to={`/companies/${b.opportunity.company.id}`}>{b.opportunity.company.name}</Link>
              {b.opportunity.contact && (
                <div className="muted small">
                  {b.opportunity.contact.full_name}
                  {b.opportunity.contact.phone && <> · <bdi dir="ltr">{b.opportunity.contact.phone}</bdi></>}
                </div>
              )}
            </dd>
            {b.opportunity.event && (
              <>
                <dt>{t("hotels.event")}</dt>
                <dd>
                  <bdi>{b.opportunity.event.name}</bdi>
                  <div className="muted small">
                    {b.opportunity.event.city} · <bdi>{formatDateRange(b.opportunity.event.start_date, b.opportunity.event.end_date, lng)}</bdi>
                  </div>
                </dd>
              </>
            )}
            {b.lead && (
              <>
                <dt>{t("bookings.lead")}</dt>
                <dd>
                  <Link to={`/leads/${b.lead.id}`}>{b.lead.company_name}</Link>
                  {b.lead.contact_name && <span className="muted small"> · {b.lead.contact_name}</span>}
                </dd>
              </>
            )}
            <dt>{t("bookings.deal")}</dt>
            <dd>
              <Link to={`/pipeline/${b.opportunity.id}`}>{b.opportunity.title}</Link>
            </dd>
            <dt>{t("quotes.quote")}</dt>
            <dd>
              <Link to={`/quotes/${b.quote.id}`}>Q-{b.quote.number}{b.quote.version > 1 ? ` v${b.quote.version}` : ""}</Link>
              <span className="muted small"> · {formatMoney(b.quote.total, b.quote.currency, lng)}</span>
            </dd>
            <dt>{t("bookings.sales_agent")}</dt>
            <dd>{b.owner.full_name}</dd>
            <dt>{t("bookings.assignee")}</dt>
            <dd>{b.assignee?.full_name ?? <span className="muted">{t("bookings.nobody")}</span>}</dd>
            <dt>{t("bookings.opened")}</dt>
            <dd>{formatDateTime(b.created_at, lng)}</dd>
            {b.confirmed_at && (
              <>
                <dt>{t("bookings.confirmed_on")}</dt>
                <dd>{formatDateTime(b.confirmed_at, lng)}</dd>
              </>
            )}
          </dl>
          {b.special_requests && (
            <>
              <h3>{t("bookings.special_requests")}</h3>
              <p className="notes">{b.special_requests}</p>
            </>
          )}
          {b.notes && (
            <>
              <h3>{t("common.notes")}</h3>
              <p className="notes">{b.notes}</p>
            </>
          )}
        </Card>
      </div>

      <Dialog open={editing?.kind === "room"} title={t("bookings.room_title")} onClose={() => setEditing(null)}>
        {editing?.kind === "room" && <RoomForm booking={b} room={editing.room} onCancel={() => setEditing(null)} onDone={(next) => saved(next, t("bookings.saved"))} />}
      </Dialog>
      <Dialog open={editing?.kind === "guest"} title={editing?.kind === "guest" && editing.guest ? t("bookings.edit_guest_title") : t("bookings.add_guest")} onClose={() => setEditing(null)}>
        {editing?.kind === "guest" && (
          <GuestForm
            booking={b}
            guest={editing.guest}
            preset={editing.roomId}
            onCancel={() => setEditing(null)}
            onDone={(next) => saved(next, editing.guest ? t("bookings.saved") : t("bookings.guest_added"))}
          />
        )}
      </Dialog>
      <Dialog open={editing?.kind === "import"} title={t("bookings.paste_list")} onClose={() => setEditing(null)}>
        {editing?.kind === "import" && (
          <ImportForm booking={b} onCancel={() => setEditing(null)} onDone={(next, n) => saved(next, t("bookings.imported", { count: n }))} />
        )}
      </Dialog>
      <Dialog open={editing?.kind === "details"} title={t("bookings.details")} onClose={() => setEditing(null)}>
        {editing?.kind === "details" && <DetailsForm booking={b} onCancel={() => setEditing(null)} onDone={(next) => saved(next, t("bookings.saved"))} />}
      </Dialog>
      <Dialog open={editing?.kind === "cancel"} title={t("bookings.cancel_title")} onClose={() => setEditing(null)}>
        {editing?.kind === "cancel" && (
          <>
            <p className="muted small">{t("bookings.cancel_hint")}</p>
            <ReasonForm
              label={t("bookings.cancel_reason")}
              busy={act.isPending}
              error={act.error}
              onCancel={() => setEditing(null)}
              onSubmit={(reason) => act.mutate({ action: "cancel", body: { reason } })}
            />
          </>
        )}
      </Dialog>
    </div>
  );
}

// Runs of three or more empty rooms are shown as one row, so a large group with few names
// yet stays readable.
type RoomRow = { no: number; guests: Guest[] } | { from: number; to: number };
function collapseEmpty(rows: { no: number; guests: Guest[] }[]): RoomRow[] {
  const out: RoomRow[] = [];
  let i = 0;
  while (i < rows.length) {
    let j = i;
    while (j < rows.length && rows[j].guests.length === 0) j++;
    if (j - i >= 3) {
      out.push({ from: rows[i].no, to: rows[j - 1].no });
      i = j;
    } else {
      out.push(rows[i]);
      i++;
    }
  }
  return out;
}

function FormButtons({ busy, onCancel, label }: { busy: boolean; onCancel: () => void; label: string }) {
  const { t } = useTranslation();
  return (
    <div className="form-actions">
      <button type="button" className="button" onClick={onCancel}>
        {t("common.cancel")}
      </button>
      <button type="submit" className="button button-primary" disabled={busy}>
        {label}
      </button>
    </div>
  );
}

// The hotel's confirmation number for a set of rooms, and rooms taken or given back.
function RoomForm({ booking, room, onDone, onCancel }: { booking: Booking; room: BookingRoom; onDone: (b: Booking) => void; onCancel: () => void }) {
  const { t } = useTranslation();
  const [confirmation, setConfirmation] = useState(room.confirmation_no ?? "");
  const [rooms, setRooms] = useState(String(room.rooms));
  const [occupancy, setOccupancy] = useState(String(room.occupancy));
  const save = useMutation({
    mutationFn: () =>
      bookingsApi.updateRoom(booking.id, room.id, {
        confirmation_no: orNull(confirmation),
        rooms: intOrNull(rooms),
        occupancy: intOrNull(occupancy),
      }),
    onSuccess: onDone,
  });
  function submit(e: FormEvent) {
    e.preventDefault();
    save.mutate();
  }
  return (
    <form className="form" onSubmit={submit} data-testid="room-form">
      <ErrorMessage error={save.error} />
      <p className="muted small">
        {room.room_block.hotel.name} · {room.room_block.room_type}
      </p>
      <TextInput label={t("bookings.confirmation_no")} value={confirmation} onChange={setConfirmation} maxLength={100} ltr hint={t("bookings.confirmation_hint")} />
      <div className="form-grid">
        <TextInput label={t("hotels.rooms")} type="number" min="0" value={rooms} onChange={setRooms} required hint={t("bookings.rooms_hint")} />
        <SelectInput label={t("bookings.room_takes")} value={occupancy} onChange={setOccupancy}>
          {[1, 2, 3, 4].map((n) => (
            <option key={n} value={n}>
              {t(`bookings.occupancy.${n}`)}
            </option>
          ))}
        </SelectInput>
      </div>
      <FormButtons busy={save.isPending} onCancel={onCancel} label={t("common.save")} />
    </form>
  );
}

// One guest: who they are, where they sleep, and when they arrive and leave if not with the
// whole group. `preset` is "roomSetId:roomNo" when adding straight into an empty bed.
function GuestForm({
  booking,
  guest,
  preset,
  onDone,
  onCancel,
}: {
  booking: Booking;
  guest: Guest | null;
  preset?: string;
  onDone: (b: Booking) => void;
  onCancel: () => void;
}) {
  const { t } = useTranslation();
  const lng = useLang();
  const rooms = (booking.rooms ?? []).filter((r) => r.rooms > 0);
  const guests = booking.guests ?? [];
  const [presetRoom, presetNo] = preset ? preset.split(":") : [undefined, undefined];
  const [f, setF] = useState({
    full_name: guest?.full_name ?? "",
    email: guest?.email ?? "",
    phone: guest?.phone ?? "",
    nationality: guest?.nationality ?? "",
    room: guest?.booking_room_id ?? presetRoom ?? (rooms.length === 1 ? rooms[0].id : ""),
    room_no: guest?.room_no ? String(guest.room_no) : (presetNo ?? ""),
    arrival: guest?.arrival ?? "",
    departure: guest?.departure ?? "",
    requests: guest?.requests ?? "",
  });
  const set = (k: keyof typeof f) => (v: string) => setF((prev) => ({ ...prev, [k]: v, ...(k === "room" ? { room_no: "" } : {}) }));
  const chosen = rooms.find((r) => r.id === f.room);
  const free = chosen ? freeRooms(chosen, guests, guest?.id) : [];
  const save = useMutation({
    mutationFn: () => {
      const input = {
        full_name: f.full_name,
        email: orNull(f.email),
        phone: orNull(f.phone),
        nationality: orNull(f.nationality),
        booking_room_id: orNull(f.room),
        room_no: f.room ? intOrNull(f.room_no) : null,
        arrival: orNull(f.arrival),
        departure: orNull(f.departure),
        requests: orNull(f.requests),
      };
      return guest ? bookingsApi.updateGuest(booking.id, guest.id, input) : bookingsApi.addGuest(booking.id, input);
    },
    onSuccess: onDone,
  });
  function submit(e: FormEvent) {
    e.preventDefault();
    save.mutate();
  }
  return (
    <form className="form" onSubmit={submit} data-testid="guest-form">
      <ErrorMessage error={save.error} />
      <TextInput label={t("bookings.guest_name")} value={f.full_name} onChange={set("full_name")} required />
      <div className="form-grid">
        <TextInput label={t("common.email")} type="email" value={f.email} onChange={set("email")} ltr />
        <TextInput label={t("common.phone")} type="tel" value={f.phone} onChange={set("phone")} ltr maxLength={40} />
      </div>
      <CountrySelect label={t("bookings.nationality")} value={f.nationality} onChange={set("nationality")} lng={lng} />
      <div className="form-grid">
        <SelectInput label={t("bookings.hotel_room")} value={f.room} onChange={set("room")}>
          <option value="">{t("bookings.no_room_yet")}</option>
          {rooms.map((r) => (
            <option key={r.id} value={r.id}>
              {r.room_block.hotel.name} · {r.room_block.room_type}
            </option>
          ))}
        </SelectInput>
        {chosen && (
          <SelectInput label={t("bookings.room")} value={f.room_no} onChange={set("room_no")}>
            <option value="">{t("bookings.first_free")}</option>
            {free.map((no) => (
              <option key={no} value={no}>
                {t("bookings.room_n", { no })}
              </option>
            ))}
          </SelectInput>
        )}
      </div>
      {chosen && (
        <>
          <p className="muted small">
            {t("bookings.dates_hint", { range: formatDateRange(chosen.room_block.check_in, chosen.room_block.check_out, lng) })}
          </p>
          <div className="form-grid">
            <TextInput label={t("bookings.arrival")} type="date" value={f.arrival} onChange={set("arrival")} min={chosen.room_block.check_in} max={chosen.room_block.check_out} />
            <TextInput label={t("bookings.departure")} type="date" value={f.departure} onChange={set("departure")} min={chosen.room_block.check_in} max={chosen.room_block.check_out} />
          </div>
        </>
      )}
      <TextInput label={t("bookings.requests")} value={f.requests} onChange={set("requests")} maxLength={1000} placeholder={t("bookings.requests_placeholder")} />
      <FormButtons busy={save.isPending} onCancel={onCancel} label={guest ? t("common.save") : t("bookings.add_guest")} />
    </form>
  );
}

// A rooming list pasted from a spreadsheet: one guest per line, columns name, email, phone,
// nationality. Everything is checked before anything is saved.
function ImportForm({ booking, onDone, onCancel }: { booking: Booking; onDone: (b: Booking, n: number) => void; onCancel: () => void }) {
  const { t } = useTranslation();
  const [text, setText] = useState("");
  const before = booking.guest_count;
  const save = useMutation({
    mutationFn: () => bookingsApi.importGuests(booking.id, text),
    onSuccess: (b) => onDone(b, b.guest_count - before),
  });
  const lines = text.split("\n").filter((l) => l.trim()).length;
  function submit(e: FormEvent) {
    e.preventDefault();
    save.mutate();
  }
  return (
    <form className="form" onSubmit={submit} data-testid="import-form">
      <ErrorMessage error={save.error} />
      <p className="muted small">{t("bookings.paste_hint")}</p>
      <TextArea label={t("bookings.paste_label")} value={text} onChange={setText} rows={8} required />
      <p className="muted small">{t("bookings.paste_count", { count: lines })}</p>
      <FormButtons busy={save.isPending} onCancel={onCancel} label={t("bookings.paste_add")} />
    </form>
  );
}

function DetailsForm({ booking, onDone, onCancel }: { booking: Booking; onDone: (b: Booking) => void; onCancel: () => void }) {
  const { t } = useTranslation();
  const { me } = useAuth();
  const canAssign = can(me, "bookings.assign");
  const assignees = useAssignees("bookings", canAssign);
  const [assignee, setAssignee] = useState(booking.assignee?.id ?? "");
  const [notes, setNotes] = useState(booking.notes ?? "");
  const [payment, setPayment] = useState<string>(booking.payment_status);
  const [paid, setPaid] = useState(String(Number(booking.amount_paid)));
  const [guests, setGuests] = useState(booking.guests_expected?.toString() ?? "");
  const [requests, setRequests] = useState(booking.special_requests ?? "");
  const save = useMutation({
    mutationFn: () =>
      bookingsApi.update(booking.id, {
        ...(canAssign ? { assignee_id: orNull(assignee) } : {}),
        notes: orNull(notes),
        payment_status: payment,
        amount_paid: paid.trim() === "" ? "0" : paid.trim(),
        guests_expected: intOrNull(guests),
        special_requests: orNull(requests),
      }),
    onSuccess: onDone,
  });
  function submit(e: FormEvent) {
    e.preventDefault();
    save.mutate();
  }
  return (
    <form className="form" onSubmit={submit} data-testid="details-form">
      <ErrorMessage error={save.error ?? assignees.error} />
      <div className="form-grid">
        <SelectInput label={t("bookings.payment_status")} value={payment} onChange={setPayment}>
          {PAYMENT_STATUSES.map((p) => (
            <option key={p} value={p}>
              {t(`bookings.payment.${p}`)}
            </option>
          ))}
        </SelectInput>
        <TextInput label={t("bookings.amount_paid", { currency: booking.quote.currency })} type="number" min="0" step="0.01" value={paid} onChange={setPaid} ltr />
        <TextInput label={t("bookings.guests_expected")} type="number" min="1" max="100000" value={guests} onChange={setGuests} />
        {canAssign && (
          <SelectInput label={t("bookings.assignee")} value={assignee} onChange={setAssignee}>
            <option value="">{t("bookings.nobody")}</option>
            {assignees.data?.map((u) => (
              <option key={u.id} value={u.id}>
                {u.full_name}
              </option>
            ))}
          </SelectInput>
        )}
      </div>
      <TextArea label={t("bookings.special_requests")} value={requests} onChange={setRequests} rows={3} />
      <TextArea label={t("common.notes")} value={notes} onChange={setNotes} rows={3} />
      <FormButtons busy={save.isPending} onCancel={onCancel} label={t("common.save")} />
    </form>
  );
}
