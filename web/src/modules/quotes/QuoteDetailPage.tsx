import { useState, type FormEvent } from "react";
import { Link, useNavigate, useParams } from "react-router-dom";
import { useMutation, useQuery, useQueryClient } from "@tanstack/react-query";
import { useTranslation } from "react-i18next";
import { blocksApi, LINE_KINDS, quotesApi, type Quote, type QuoteAction, type QuoteLine } from "../../api/hotels";
import { bookingsApi } from "../../api/bookings";
import { useAuth } from "../../auth/AuthProvider";
import { can } from "../../auth/permissions";
import { Badge, Card, Dialog, ErrorMessage, Notice, PageHeader, useLang } from "../../components/ui";
import { intOrNull, SelectInput, TextArea, TextInput } from "../../components/inputs";
import { formatDate, formatDateRange, formatDateTime, formatMoney } from "../../i18n/format";
import { ReasonForm } from "../leads/LeadDetailPage";
import { MarginBadge, QuoteStatusBadge } from "../hotels/shared";

export function QuoteDetailPage() {
  const { id = "" } = useParams();
  const { t } = useTranslation();
  const lng = useLang();
  const { me } = useAuth();
  const navigate = useNavigate();
  const queryClient = useQueryClient();
  const key = ["quotes", "detail", id];
  const quote = useQuery({ queryKey: key, queryFn: () => quotesApi.get(id) });
  const [notice, setNotice] = useState<string | null>(null);
  const [asking, setAsking] = useState<"reject" | "decline" | null>(null);
  const [addingRoom, setAddingRoom] = useState(false);
  const [addingService, setAddingService] = useState(false);
  const [editingLine, setEditingLine] = useState<QuoteLine | null>(null);
  const [editingTerms, setEditingTerms] = useState(false);
  const [booking, setBooking] = useState(false);
  const canWrite = can(me, "packages.write");
  const seesCost = can(me, "pricing.cost.read");

  const saved = async (q: Quote, message?: string) => {
    queryClient.setQueryData(["quotes", "detail", q.id], q);
    await queryClient.invalidateQueries({ queryKey: ["quotes"], refetchType: "none" });
    await queryClient.invalidateQueries({ queryKey: ["opportunities"] });
    await queryClient.invalidateQueries({ queryKey: ["room-blocks"] });
    await queryClient.invalidateQueries({ queryKey: ["dashboard"] });
    if (message) setNotice(message);
  };

  const act = useMutation({
    mutationFn: ({ action, body }: { action: QuoteAction; body?: Record<string, unknown> }) => quotesApi.act(id, action, body),
    onSuccess: async (q, { action }) => {
      setAsking(null);
      await saved(q, t(`quotes.done.${action}`, { label: q.label }));
      if (action === "revise") navigate(`/quotes/${q.id}`);
    },
  });
  const removeLine = useMutation({
    mutationFn: (lineId: string) => quotesApi.deleteLine(id, lineId),
    onSuccess: (q) => saved(q, t("quotes.line_removed")),
  });

  if (quote.isPending) return <p role="status">{t("common.loading")}</p>;
  if (quote.error) return <ErrorMessage error={quote.error} />;
  const q = quote.data;
  const draft = q.status === "draft";
  const editable = draft && canWrite;
  const money = (v: string | undefined | null) => formatMoney(v, q.currency, lng);
  const lines = q.lines ?? [];
  const button = (action: QuoteAction, label: string, primary = false) => (
    <button
      type="button"
      className={`button ${primary ? "button-primary" : ""}`}
      disabled={act.isPending}
      onClick={() => act.mutate({ action })}
    >
      {label}
    </button>
  );

  return (
    <div className="quote-page">
      <p className="breadcrumb no-print">
        <Link to={`/pipeline/${q.opportunity.id}`}>← {q.opportunity.title}</Link>
      </p>
      <PageHeader
        title={`${t("quotes.quote")} ${q.label}`}
        subtitle={`${q.opportunity.company.name}${q.opportunity.event ? ` · ${q.opportunity.event.name}` : ""}`}
        action={
          <div className="action-row no-print" data-testid="quote-actions">
            {canWrite && draft && button("submit", t("quotes.actions.submit"), true)}
            {canWrite && (q.status === "pending_approval" || q.status === "approved") && button("reopen", t("quotes.actions.reopen"))}
            {q.can_approve && button("approve", t("quotes.actions.approve"), true)}
            {q.can_approve && (
              <button type="button" className="button" onClick={() => setAsking("reject")}>
                {t("quotes.actions.reject")}
              </button>
            )}
            {canWrite && q.status === "approved" && button("send", t("quotes.actions.send"), true)}
            {canWrite && q.status === "sent" && button("accept", t("quotes.actions.accept"), true)}
            {canWrite && q.status === "sent" && (
              <button type="button" className="button" onClick={() => setAsking("decline")}>
                {t("quotes.actions.decline")}
              </button>
            )}
            {canWrite && (q.status === "sent" || q.status === "declined") && button("revise", t("quotes.actions.revise"))}
            {q.booking_id && (
              <Link className="button button-primary" to={`/bookings/${q.booking_id}`}>
                {t("bookings.deal_booking")}
              </Link>
            )}
            {!q.booking_id && q.status === "accepted" && can(me, "bookings.create") && (
              <button type="button" className="button button-primary" onClick={() => setBooking(true)}>
                {t("bookings.create")}
              </button>
            )}
            <button type="button" className="button button-ghost" onClick={() => window.print()}>
              {t("quotes.print")}
            </button>
          </div>
        }
      />
      {notice && <Notice>{notice}</Notice>}
      <ErrorMessage error={act.error ?? removeLine.error} />
      {q.review_note && draft && (
        <p className="alert alert-warn" role="status" data-testid="review-note">
          {t("quotes.sent_back", { note: q.review_note })}
        </p>
      )}

      <div className="quote-status no-print">
        <QuoteStatusBadge status={q.status} />
        <MarginBadge band={q.margin_band} />
        {q.status === "pending_approval" && <ApprovalSummary quote={q} />}
        {q.decline_reason && <span className="muted small">{t("quotes.declined_because", { reason: q.decline_reason })}</span>}
      </div>

      <div className="print-only quote-print-head">
        <strong>{t("app.name")}</strong>
        <span>
          {t("quotes.prepared_for", { company: q.opportunity.company.name })}
          {q.opportunity.contact && ` · ${q.opportunity.contact.full_name}`}
        </span>
        <span>{formatDate(q.updated_at.slice(0, 10), lng)}</span>
      </div>

      <div className="grid detail-grid">
        <Card
          title={t("quotes.lines")}
          action={
            editable && (
              <div className="action-row no-print">
                <button type="button" className="button button-small button-primary" onClick={() => setAddingRoom(true)} disabled={!q.opportunity.event}>
                  {t("quotes.add_rooms")}
                </button>
                <button type="button" className="button button-small" onClick={() => setAddingService(true)}>
                  {t("quotes.add_service")}
                </button>
              </div>
            )
          }
          testId="quote-lines"
        >
          {editable && !q.opportunity.event && <p className="muted small no-print">{t("quotes.no_event_hint")}</p>}
          {lines.length === 0 ? (
            <p className="muted">{t("quotes.no_lines")}</p>
          ) : (
            <div className="table-wrap">
              <table className="table quote-lines">
                <thead>
                  <tr>
                    <th scope="col">{t("quotes.item")}</th>
                    <th scope="col" className="num">{t("quotes.qty")}</th>
                    <th scope="col" className="num">{t("pipeline.nights")}</th>
                    <th scope="col" className="num">{t("quotes.unit_price")}</th>
                    {seesCost && <th scope="col" className="num no-print">{t("quotes.unit_cost")}</th>}
                    <th scope="col" className="num">{t("quotes.line_total")}</th>
                    {editable && <th scope="col" className="no-print"><span className="visually-hidden">{t("common.actions")}</span></th>}
                  </tr>
                </thead>
                <tbody>
                  {lines.map((l) => (
                    <tr key={l.id}>
                      <td>
                        <span className="cell-primary">{l.description}</span>
                        <div className="muted small">
                          {t(`quotes.kinds.${l.kind}`)}
                          {l.room_block && (
                            <>
                              {" · "}
                              <bdi>{formatDateRange(l.room_block.check_in, l.room_block.check_out, lng)}</bdi>
                              {l.room_block.breakfast && ` · ${t("hotels.with_breakfast")}`}
                            </>
                          )}
                        </div>
                      </td>
                      <td className="num">{l.quantity}</td>
                      <td className="num">{l.kind === "room" ? l.nights : "—"}</td>
                      <td className="num">{money(l.unit_price)}</td>
                      {seesCost && <td className="num muted no-print">{money(l.unit_cost)}</td>}
                      <td className="num">{money(l.line_total)}</td>
                      {editable && (
                        <td className="no-print">
                          <div className="action-row">
                            <button type="button" className="button button-small" onClick={() => setEditingLine(l)} aria-label={t("quotes.edit_line", { name: l.description })}>
                              {t("common.edit")}
                            </button>
                            <button
                              type="button"
                              className="button button-small button-ghost"
                              disabled={removeLine.isPending}
                              onClick={() => removeLine.mutate(l.id)}
                              aria-label={t("quotes.remove_line", { name: l.description })}
                            >
                              ×
                            </button>
                          </div>
                        </td>
                      )}
                    </tr>
                  ))}
                </tbody>
              </table>
            </div>
          )}
          {q.notes && <p className="notes">{q.notes}</p>}
        </Card>

        <Card
          title={t("quotes.totals")}
          action={editable && <button type="button" className="button button-small no-print" onClick={() => setEditingTerms(true)}>{t("common.edit")}</button>}
          testId="quote-totals"
        >
          <dl className="facts totals">
            <dt>{t("quotes.subtotal")}</dt>
            <dd>{money(q.subtotal)}</dd>
            <dt>{t("quotes.discount", { pct: Number(q.discount_pct) })}</dt>
            <dd>{Number(q.discount_total) > 0 ? `− ${money(q.discount_total)}` : "—"}</dd>
            <dt className="total-row">{t("quotes.total")}</dt>
            <dd className="total-row">{money(q.total)}</dd>
            <dt>{t("quotes.valid_until")}</dt>
            <dd>{q.valid_until ? formatDate(q.valid_until, lng) : "—"}</dd>
          </dl>
          <div className="no-print">
            {seesCost && q.cost_total !== undefined && (
              <dl className="facts totals" data-testid="quote-cost">
                <dt>{t("quotes.cost")}</dt>
                <dd>{money(q.cost_total)}</dd>
                <dt>{t("quotes.margin")}</dt>
                <dd className={q.margin_band === "below_floor" ? "text-warn" : undefined}>
                  {money(q.margin)} {q.margin_pct && <span className="muted">({Number(q.margin_pct)}%)</span>}
                </dd>
              </dl>
            )}
            <p className="muted small">
              {t("quotes.rules_note", { floor: Number(q.floor_pct), limit: Number(q.discount_limit_pct) })}
            </p>
            <dl className="facts totals">
              <dt>{t("pipeline.owner")}</dt>
              <dd>{q.owner.full_name}</dd>
              {q.submitted_at && (
                <>
                  <dt>{t("quotes.submitted")}</dt>
                  <dd>{formatDateTime(q.submitted_at, lng)}</dd>
                </>
              )}
              {q.sent_at && (
                <>
                  <dt>{t("quotes.sent")}</dt>
                  <dd>{formatDateTime(q.sent_at, lng)}</dd>
                </>
              )}
            </dl>
          </div>
        </Card>
      </div>

      <Dialog open={asking !== null} title={asking === "reject" ? t("quotes.reject_title") : t("quotes.decline_title")} onClose={() => setAsking(null)}>
        {asking && (
          <ReasonForm
            label={asking === "reject" ? t("quotes.reject_reason") : t("quotes.decline_reason")}
            busy={act.isPending}
            error={act.error}
            onCancel={() => setAsking(null)}
            onSubmit={(reason) => act.mutate({ action: asking, body: { reason } })}
          />
        )}
      </Dialog>
      <Dialog open={addingRoom} title={t("quotes.add_rooms")} onClose={() => setAddingRoom(false)}>
        {addingRoom && (
          <RoomLineForm
            quote={q}
            onCancel={() => setAddingRoom(false)}
            onDone={async (next) => {
              setAddingRoom(false);
              await saved(next, t("quotes.line_added"));
            }}
          />
        )}
      </Dialog>
      <Dialog open={addingService || editingLine !== null} title={editingLine ? t("quotes.edit_line_title") : t("quotes.add_service")} onClose={() => { setAddingService(false); setEditingLine(null); }}>
        {(addingService || editingLine) && (
          <ServiceLineForm
            quote={q}
            line={editingLine}
            seesCost={seesCost}
            onCancel={() => {
              setAddingService(false);
              setEditingLine(null);
            }}
            onDone={async (next) => {
              setAddingService(false);
              setEditingLine(null);
              await saved(next, t("quotes.line_saved"));
            }}
          />
        )}
      </Dialog>
      <Dialog open={booking} title={t("bookings.create_title")} onClose={() => setBooking(false)}>
        {booking && (
          <CreateBookingForm
            quote={q}
            onCancel={() => setBooking(false)}
            onDone={async (bookingId) => {
              setBooking(false);
              await queryClient.invalidateQueries({ queryKey: ["quotes"] });
              await queryClient.invalidateQueries({ queryKey: ["bookings"] });
              await queryClient.invalidateQueries({ queryKey: ["dashboard"] });
              navigate(`/bookings/${bookingId}`);
            }}
          />
        )}
      </Dialog>
      <Dialog open={editingTerms} title={t("quotes.terms_title")} onClose={() => setEditingTerms(false)}>
        {editingTerms && (
          <TermsForm
            quote={q}
            onCancel={() => setEditingTerms(false)}
            onDone={async (next) => {
              setEditingTerms(false);
              await saved(next, t("quotes.saved"));
            }}
          />
        )}
      </Dialog>
    </div>
  );
}

function ApprovalSummary({ quote }: { quote: Quote }) {
  const { t } = useTranslation();
  const item = (needed: boolean, by: { full_name: string } | null, label: string) =>
    needed && (
      <Badge tone={by ? "good" : "warn"}>
        {label}: {by ? t("quotes.approved_by", { name: by.full_name }) : t("quotes.waiting")}
      </Badge>
    );
  return (
    <span className="action-row" data-testid="approvals">
      {item(quote.needs_discount_approval, quote.discount_approved_by, t("quotes.discount_approval"))}
      {item(quote.needs_floor_approval, quote.floor_approved_by, t("quotes.floor_approval"))}
    </span>
  );
}

// Rooms come from the blocks contracted for the deal's event. The price defaults to the list
// rate (cost plus the event's markup, converted to the quote currency) unless typed.
function RoomLineForm({ quote, onDone, onCancel }: { quote: Quote; onDone: (q: Quote) => void; onCancel: () => void }) {
  const { t } = useTranslation();
  const lng = useLang();
  const eventId = quote.opportunity.event?.id ?? "";
  const blocks = useQuery({
    queryKey: ["room-blocks", { eventId, available: 1 }],
    queryFn: () => blocksApi.list({ event_id: eventId, available: 1 }),
    enabled: eventId !== "",
  });
  const [blockId, setBlockId] = useState("");
  const [quantity, setQuantity] = useState("");
  const [price, setPrice] = useState("");
  const chosen = blocks.data?.find((b) => b.id === blockId);
  const add = useMutation({
    mutationFn: () =>
      quotesApi.addLine(quote.id, {
        kind: "room",
        room_block_id: blockId,
        quantity: intOrNull(quantity),
        unit_price: price.trim() || null,
      }),
    onSuccess: onDone,
  });
  function submit(e: FormEvent) {
    e.preventDefault();
    add.mutate();
  }
  return (
    <form className="form" onSubmit={submit} data-testid="room-line-form">
      <ErrorMessage error={add.error} />
      {blocks.data?.length === 0 && <p className="muted">{t("quotes.no_blocks_for_event")}</p>}
      <SelectInput label={t("quotes.block")} value={blockId} onChange={setBlockId} required>
        <option value="">{t("quotes.choose_block")}</option>
        {blocks.data?.map((b) => (
          <option key={b.id} value={b.id}>
            {b.hotel.name} · {b.room_type} · {t("quotes.rooms_left", { count: b.available })}
          </option>
        ))}
      </SelectInput>
      {chosen && (
        <p className="muted small" data-testid="block-hint">
          <bdi>{formatDateRange(chosen.check_in, chosen.check_out, lng)}</bdi> · {t("hotels.nights_count", { count: chosen.nights })} ·{" "}
          {t("quotes.list_rate_hint", { rate: formatMoney(chosen.list_rate, chosen.currency, lng) })}
          {chosen.currency !== quote.currency && ` ${t("quotes.converted_hint", { currency: quote.currency })}`}
        </p>
      )}
      <div className="form-grid">
        <TextInput label={t("hotels.rooms")} type="number" min="1" max={chosen ? String(chosen.available) : undefined} value={quantity} onChange={setQuantity} required />
        <TextInput
          label={t("quotes.price_per_night", { currency: quote.currency })}
          type="number"
          min="0"
          step="0.01"
          value={price}
          onChange={setPrice}
          ltr
          hint={t("quotes.price_blank_hint")}
        />
      </div>
      <div className="form-actions">
        <button type="button" className="button" onClick={onCancel}>
          {t("common.cancel")}
        </button>
        <button type="submit" className="button button-primary" disabled={add.isPending}>
          {t("quotes.add")}
        </button>
      </div>
    </form>
  );
}

// Transfers, exhibition passes, meeting rooms and the like: priced by hand, with what the
// service costs the agency. Also edits any line (rooms: quantity, nights and price only).
function ServiceLineForm({
  quote,
  line,
  seesCost,
  onDone,
  onCancel,
}: {
  quote: Quote;
  line: QuoteLine | null;
  seesCost: boolean;
  onDone: (q: Quote) => void;
  onCancel: () => void;
}) {
  const { t } = useTranslation();
  const room = line?.kind === "room";
  const [kind, setKind] = useState(line?.kind ?? "transfer");
  const [description, setDescription] = useState(line?.description ?? "");
  const [quantity, setQuantity] = useState(line?.quantity.toString() ?? "1");
  const [nights, setNights] = useState(line?.nights.toString() ?? "1");
  const [cost, setCost] = useState(line?.unit_cost ? String(Number(line.unit_cost)) : "");
  const [price, setPrice] = useState(line ? String(Number(line.unit_price)) : "");
  const save = useMutation({
    mutationFn: () => {
      const input: Record<string, unknown> = {
        description: description.trim(),
        quantity: intOrNull(quantity),
        unit_price: price.trim(),
      };
      if (room) input.nights = intOrNull(nights);
      if (!room && (cost.trim() !== "" || !line)) input.unit_cost = cost.trim();
      return line ? quotesApi.updateLine(quote.id, line.id, input) : quotesApi.addLine(quote.id, { ...input, kind });
    },
    onSuccess: onDone,
  });
  function submit(e: FormEvent) {
    e.preventDefault();
    save.mutate();
  }
  return (
    <form className="form" onSubmit={submit} data-testid="service-line-form">
      <ErrorMessage error={save.error} />
      <div className="form-grid">
        {!line && (
          <SelectInput label={t("quotes.kind")} value={kind} onChange={(v) => setKind(v as typeof kind)}>
            {LINE_KINDS.filter((k) => k !== "room").map((k) => (
              <option key={k} value={k}>
                {t(`quotes.kinds.${k}`)}
              </option>
            ))}
          </SelectInput>
        )}
        <TextInput label={t("quotes.description")} value={description} onChange={setDescription} required maxLength={300} />
        <TextInput label={t("quotes.qty")} type="number" min="1" value={quantity} onChange={setQuantity} required />
        {room && <TextInput label={t("pipeline.nights")} type="number" min="1" max="365" value={nights} onChange={setNights} required />}
        {!room && (!line || seesCost) && (
          <TextInput
            label={t("quotes.unit_cost_currency", { currency: quote.currency })}
            type="number"
            min="0"
            step="0.01"
            value={cost}
            onChange={setCost}
            required={!line}
            ltr
            hint={t("quotes.unit_cost_hint")}
          />
        )}
        <TextInput label={t("quotes.unit_price_currency", { currency: quote.currency })} type="number" min="0" step="0.01" value={price} onChange={setPrice} required ltr />
      </div>
      <div className="form-actions">
        <button type="button" className="button" onClick={onCancel}>
          {t("common.cancel")}
        </button>
        <button type="submit" className="button button-primary" disabled={save.isPending}>
          {t("common.save")}
        </button>
      </div>
    </form>
  );
}

function TermsForm({ quote, onDone, onCancel }: { quote: Quote; onDone: (q: Quote) => void; onCancel: () => void }) {
  const { t } = useTranslation();
  const [discount, setDiscount] = useState(String(Number(quote.discount_pct)));
  const [validUntil, setValidUntil] = useState(quote.valid_until ?? "");
  const [notes, setNotes] = useState(quote.notes ?? "");
  const save = useMutation({
    mutationFn: () => quotesApi.update(quote.id, { discount_pct: discount.trim() || "0", valid_until: validUntil || null, notes: notes.trim() || null }),
    onSuccess: onDone,
  });
  function submit(e: FormEvent) {
    e.preventDefault();
    save.mutate();
  }
  return (
    <form className="form" onSubmit={submit} data-testid="terms-form">
      <ErrorMessage error={save.error} />
      <div className="form-grid">
        <TextInput
          label={t("quotes.discount_pct")}
          type="number"
          min="0"
          max="100"
          step="0.01"
          value={discount}
          onChange={setDiscount}
          ltr
          hint={t("quotes.discount_hint", { limit: Number(quote.discount_limit_pct) })}
        />
        <TextInput label={t("quotes.valid_until")} type="date" value={validUntil} onChange={setValidUntil} />
      </div>
      <TextArea label={t("quotes.client_notes")} value={notes} onChange={setNotes} />
      <div className="form-actions">
        <button type="button" className="button" onClick={onCancel}>
          {t("common.cancel")}
        </button>
        <button type="submit" className="button button-primary" disabled={save.isPending}>
          {t("common.save")}
        </button>
      </div>
    </form>
  );
}

// Sales books the deal once the client has paid: a deposit or the full amount. The booking then
// waits for the booking team to pick it up.
function CreateBookingForm({ quote, onDone, onCancel }: { quote: Quote; onDone: (bookingId: string) => void; onCancel: () => void }) {
  const { t } = useTranslation();
  const lng = useLang();
  const [payment, setPayment] = useState("deposit");
  const [paid, setPaid] = useState("");
  const [guests, setGuests] = useState("");
  const [requests, setRequests] = useState("");
  const [notes, setNotes] = useState("");
  const save = useMutation({
    mutationFn: () =>
      bookingsApi.create({
        quote_id: quote.id,
        payment_status: payment,
        amount_paid: paid.trim(),
        guests_expected: intOrNull(guests),
        special_requests: requests.trim() || null,
        notes: notes.trim() || null,
      }),
    onSuccess: (b) => onDone(b.id),
  });
  function submit(e: FormEvent) {
    e.preventDefault();
    save.mutate();
  }
  return (
    <form className="form" onSubmit={submit} data-testid="create-booking-form">
      <p className="muted small">{t("bookings.create_hint", { total: formatMoney(quote.total, quote.currency, lng) })}</p>
      <ErrorMessage error={save.error} />
      <div className="form-grid">
        <SelectInput label={t("bookings.payment_status")} value={payment} onChange={setPayment}>
          <option value="deposit">{t("bookings.payment.deposit")}</option>
          <option value="paid">{t("bookings.payment.paid")}</option>
        </SelectInput>
        <TextInput
          label={t("bookings.amount_paid", { currency: quote.currency })}
          type="number"
          min="0.01"
          step="0.01"
          value={paid}
          onChange={setPaid}
          required
          ltr
        />
        <TextInput label={t("bookings.guests_expected")} type="number" min="1" max="100000" value={guests} onChange={setGuests} />
      </div>
      <TextArea label={t("bookings.special_requests")} value={requests} onChange={setRequests} rows={3} />
      <TextArea label={t("common.notes")} value={notes} onChange={setNotes} rows={2} />
      <div className="form-actions">
        <button type="button" className="button" onClick={onCancel}>
          {t("common.cancel")}
        </button>
        <button type="submit" className="button button-primary" disabled={save.isPending}>
          {save.isPending ? t("common.saving") : t("bookings.create")}
        </button>
      </div>
    </form>
  );
}
