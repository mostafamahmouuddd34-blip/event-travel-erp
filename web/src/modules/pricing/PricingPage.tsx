import { useState, type FormEvent } from "react";
import { useMutation, useQuery, useQueryClient } from "@tanstack/react-query";
import { useTranslation } from "react-i18next";
import { pricingApi, type PriceRule, type PricingState } from "../../api/hotels";
import { eventsApi } from "../../api/sales";
import { useAuth } from "../../auth/AuthProvider";
import { can } from "../../auth/permissions";
import { Card, Dialog, ErrorMessage, Notice, PageHeader, useLang } from "../../components/ui";
import { SelectInput, TextInput } from "../../components/inputs";
import { formatDate, formatRelative } from "../../i18n/format";
import { CURRENCIES } from "../sales/shared";

const pct = (value: string) => `${Number(value)}%`;

// Markup, margin floor and discount limit (a default plus per-event overrides), and the
// exchange rates that convert supplier cost into the quote currency.
export function PricingPage() {
  const { t } = useTranslation();
  const lng = useLang();
  const { me } = useAuth();
  const queryClient = useQueryClient();
  const canWrite = can(me, "pricing.write");
  const state = useQuery({ queryKey: ["pricing"], queryFn: pricingApi.get });
  const [editing, setEditing] = useState<{ eventId: string | null; rule: PriceRule | null } | null>(null);
  const [rateFor, setRateFor] = useState<string | null>(null);
  const [notice, setNotice] = useState<string | null>(null);

  const done = (message: string) => async (next: PricingState) => {
    queryClient.setQueryData(["pricing"], next);
    await queryClient.invalidateQueries({ queryKey: ["room-blocks"] });
    setNotice(message);
    setEditing(null);
    setRateFor(null);
  };
  const remove = useMutation({ mutationFn: pricingApi.deleteRule, onSuccess: done(t("pricing.rule_removed")) });

  if (state.isPending) return <p role="status">{t("common.loading")}</p>;
  if (state.error) return <ErrorMessage error={state.error} />;
  const s = state.data;

  return (
    <div>
      <PageHeader title={t("pricing.title")} subtitle={t("pricing.subtitle")} />
      {notice && <Notice>{notice}</Notice>}
      <ErrorMessage error={remove.error} />

      <div className="grid grid-2">
        <Card
          title={t("pricing.default_rule")}
          action={canWrite && <button type="button" className="button button-small" onClick={() => setEditing({ eventId: null, rule: s.default })}>{t("common.edit")}</button>}
          testId="default-rule"
        >
          <dl className="facts">
            <dt>{t("pricing.markup")}</dt>
            <dd>{pct(s.default.markup_pct)}</dd>
            <dt>{t("pricing.floor")}</dt>
            <dd>{pct(s.default.floor_pct)}</dd>
            <dt>{t("pricing.discount_limit")}</dt>
            <dd>{pct(s.default.discount_limit_pct)}</dd>
          </dl>
          <p className="muted small">{t("pricing.rules_explain")}</p>
        </Card>

        <Card title={t("pricing.fx_title")} testId="fx-rates">
          <table className="table">
            <thead>
              <tr>
                <th scope="col">{t("pipeline.currency")}</th>
                <th scope="col">{t("pricing.usd_rate")}</th>
                <th scope="col">{t("pricing.updated")}</th>
                {canWrite && <th scope="col"><span className="visually-hidden">{t("common.actions")}</span></th>}
              </tr>
            </thead>
            <tbody>
              {s.fx.map((r) => (
                <tr key={r.currency}>
                  <td>{r.currency}</td>
                  <td dir="ltr" className="ltr-value">{r.currency === "USD" ? "1" : Number(r.usd_rate).toString()}</td>
                  <td className="muted small">{r.updated_by ? `${r.updated_by.full_name} · ${formatRelative(r.updated_at, lng)}` : "—"}</td>
                  {canWrite && (
                    <td>
                      {r.currency !== "USD" && (
                        <button type="button" className="button button-small" onClick={() => setRateFor(r.currency)} aria-label={t("pricing.edit_rate_for", { currency: r.currency })}>
                          {t("common.edit")}
                        </button>
                      )}
                    </td>
                  )}
                </tr>
              ))}
            </tbody>
          </table>
          {canWrite && (
            <div className="form-actions">
              <button type="button" className="button button-small" onClick={() => setRateFor("")}>
                {t("pricing.add_rate")}
              </button>
            </div>
          )}
          <p className="muted small">{t("pricing.fx_explain")}</p>
        </Card>
      </div>

      <Card
        title={t("pricing.event_rules")}
        action={canWrite && <button type="button" className="button button-small button-primary" onClick={() => setEditing({ eventId: "", rule: null })}>{t("pricing.add_event_rule")}</button>}
        testId="event-rules"
      >
        {s.events.length === 0 ? (
          <p className="muted">{t("pricing.no_event_rules")}</p>
        ) : (
          <div className="table-wrap">
            <table className="table">
              <thead>
                <tr>
                  <th scope="col">{t("hotels.event")}</th>
                  <th scope="col">{t("pricing.markup")}</th>
                  <th scope="col">{t("pricing.floor")}</th>
                  <th scope="col">{t("pricing.discount_limit")}</th>
                  <th scope="col">{t("pricing.updated")}</th>
                  {canWrite && <th scope="col"><span className="visually-hidden">{t("common.actions")}</span></th>}
                </tr>
              </thead>
              <tbody>
                {s.events.map((r) => (
                  <tr key={r.event?.id}>
                    <td>
                      <bdi>{r.event?.name}</bdi>
                      <div className="muted small">{formatDate(r.event?.start_date, lng)}</div>
                    </td>
                    <td>{pct(r.markup_pct)}</td>
                    <td>{pct(r.floor_pct)}</td>
                    <td>{pct(r.discount_limit_pct)}</td>
                    <td className="muted small">{r.updated_by ? `${r.updated_by.full_name} · ${formatRelative(r.updated_at, lng)}` : "—"}</td>
                    {canWrite && (
                      <td>
                        <div className="action-row">
                          <button type="button" className="button button-small" onClick={() => setEditing({ eventId: r.event?.id ?? "", rule: r })}>
                            {t("common.edit")}
                          </button>
                          <button type="button" className="button button-small button-ghost" disabled={remove.isPending} onClick={() => r.event && remove.mutate(r.event.id)}>
                            {t("pricing.use_default")}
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
      </Card>

      <Dialog open={editing !== null} title={editing?.eventId === null ? t("pricing.default_rule") : t("pricing.event_rule")} onClose={() => setEditing(null)}>
        {editing && <RuleForm eventId={editing.eventId} rule={editing.rule} taken={s.events.map((r) => r.event?.id ?? "")} onCancel={() => setEditing(null)} onDone={done(t("pricing.rule_saved"))} />}
      </Dialog>
      <Dialog open={rateFor !== null} title={t("pricing.fx_title")} onClose={() => setRateFor(null)}>
        {rateFor !== null && (
          <RateForm currency={rateFor} current={s.fx.find((r) => r.currency === rateFor)?.usd_rate} known={s.fx.map((r) => r.currency)} onCancel={() => setRateFor(null)} onDone={done(t("pricing.rate_saved"))} />
        )}
      </Dialog>
    </div>
  );
}

function RuleForm({
  eventId,
  rule,
  taken,
  onDone,
  onCancel,
}: {
  eventId: string | null;
  rule: PriceRule | null;
  taken: string[];
  onDone: (s: PricingState) => void;
  onCancel: () => void;
}) {
  const { t } = useTranslation();
  const lng = useLang();
  const [event, setEvent] = useState(eventId ?? "");
  const [markup, setMarkup] = useState(rule ? String(Number(rule.markup_pct)) : "20");
  const [floor, setFloor] = useState(rule ? String(Number(rule.floor_pct)) : "10");
  const [limit, setLimit] = useState(rule ? String(Number(rule.discount_limit_pct)) : "5");
  const events = useQuery({ queryKey: ["events", "for-blocks"], queryFn: () => eventsApi.list({ upcoming: 1, status: "approved" }), enabled: eventId === "" });
  const save = useMutation({
    mutationFn: () =>
      pricingApi.putRule({ event_id: eventId === null ? null : event, markup_pct: markup, floor_pct: floor, discount_limit_pct: limit }),
    onSuccess: onDone,
  });
  function submit(e: FormEvent) {
    e.preventDefault();
    save.mutate();
  }
  return (
    <form className="form" onSubmit={submit} data-testid="rule-form">
      <ErrorMessage error={save.error} />
      {eventId === "" && (
        <SelectInput label={t("hotels.event")} value={event} onChange={setEvent} required>
          <option value="">{t("hotels.choose_event")}</option>
          {events.data
            ?.filter((ev) => !taken.includes(ev.id))
            .map((ev) => (
              <option key={ev.id} value={ev.id}>
                {ev.name} · {formatDate(ev.start_date, lng)}
              </option>
            ))}
        </SelectInput>
      )}
      {rule?.event && <p><bdi>{rule.event.name}</bdi></p>}
      <div className="form-grid">
        <TextInput label={t("pricing.markup_pct")} type="number" min="0" max="1000" step="0.01" value={markup} onChange={setMarkup} required ltr hint={t("pricing.markup_hint")} />
        <TextInput label={t("pricing.floor_pct")} type="number" min="0" max="99" step="0.01" value={floor} onChange={setFloor} required ltr hint={t("pricing.floor_hint")} />
        <TextInput label={t("pricing.discount_limit_pct")} type="number" min="0" max="100" step="0.01" value={limit} onChange={setLimit} required ltr hint={t("pricing.discount_hint")} />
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

function RateForm({
  currency,
  current,
  known,
  onDone,
  onCancel,
}: {
  currency: string;
  current?: string;
  known: string[];
  onDone: (s: PricingState) => void;
  onCancel: () => void;
}) {
  const { t } = useTranslation();
  const choices = CURRENCIES.filter((c) => c !== "USD" && !known.includes(c));
  const [code, setCode] = useState(currency || choices[0] || "");
  const [rate, setRate] = useState(current ? String(Number(current)) : "");
  const save = useMutation({ mutationFn: () => pricingApi.putRate(code, rate.trim()), onSuccess: onDone });
  function submit(e: FormEvent) {
    e.preventDefault();
    save.mutate();
  }
  return (
    <form className="form" onSubmit={submit} data-testid="rate-form">
      <ErrorMessage error={save.error} />
      <div className="form-grid">
        {currency ? (
          <TextInput label={t("pipeline.currency")} value={currency} onChange={() => undefined} disabled />
        ) : (
          <SelectInput label={t("pipeline.currency")} value={code} onChange={setCode} required>
            {choices.map((c) => (
              <option key={c} value={c}>
                {c}
              </option>
            ))}
          </SelectInput>
        )}
        <TextInput
          label={t("pricing.usd_rate")}
          type="number"
          min="0.00000001"
          step="0.00000001"
          value={rate}
          onChange={setRate}
          required
          ltr
          hint={t("pricing.usd_rate_hint", { currency: code || "EUR" })}
        />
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
