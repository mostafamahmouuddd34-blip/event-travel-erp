import { useState, type FormEvent } from "react";
import { useMutation, useQuery, useQueryClient } from "@tanstack/react-query";
import { useTranslation } from "react-i18next";
import { BLOCK_STATUSES, blocksApi, hotelsApi, type RoomBlock } from "../../api/hotels";
import { eventsApi } from "../../api/sales";
import { ErrorMessage, useLang } from "../../components/ui";
import { intOrNull, orNull, SelectInput, TextArea, TextInput } from "../../components/inputs";
import { formatDate } from "../../i18n/format";
import { CURRENCIES } from "../sales/shared";

// A room block: rooms contracted at one hotel for the nights around one event. Only people
// with cost access open this form, so the net rate is always shown here.
export function RoomBlockForm({
  block,
  hotelId,
  eventId,
  onDone,
  onCancel,
}: {
  block: RoomBlock | null;
  hotelId?: string;
  eventId?: string;
  onDone: (saved: RoomBlock) => void;
  onCancel: () => void;
}) {
  const { t } = useTranslation();
  const lng = useLang();
  const queryClient = useQueryClient();
  const [f, setF] = useState({
    hotel_id: block?.hotel.id ?? hotelId ?? "",
    event_id: block?.event.id ?? eventId ?? "",
    room_type: block?.room_type ?? "",
    rooms: block?.rooms.toString() ?? "",
    check_in: block?.check_in ?? "",
    check_out: block?.check_out ?? "",
    net_rate: block?.net_rate ? String(Number(block.net_rate)) : "",
    currency: block?.currency ?? "USD",
    breakfast: block?.breakfast ?? false,
    distance_km: block?.distance_km ? String(Number(block.distance_km)) : "",
    release_date: block?.release_date ?? "",
    attrition_pct: block?.attrition_pct.toString() ?? "20",
    cancellation_terms: block?.cancellation_terms ?? "",
    status: block?.status ?? "tentative",
    notes: block?.notes ?? "",
  });
  const set = (key: keyof typeof f) => (value: string) => setF((cur) => ({ ...cur, [key]: value }));

  const events = useQuery({
    queryKey: ["events", "for-blocks"],
    queryFn: () => eventsApi.list({ upcoming: 1, status: "approved" }),
    enabled: !eventId && !block,
  });
  // Hotels in the show's city are listed first.
  const nearCity = events.data?.find((e) => e.id === f.event_id)?.city ?? "";
  const hotels = useQuery({
    queryKey: ["hotels", "picker", nearCity],
    queryFn: () => hotelsApi.list({ active: 1, near_city: nearCity }),
    enabled: !hotelId && !block,
  });

  // When an event is picked, suggest the night before it starts to the day it ends.
  function pickEvent(value: string) {
    const ev = events.data?.find((e) => e.id === value);
    setF((cur) => {
      const next = { ...cur, event_id: value };
      if (ev && !cur.check_in && !cur.check_out) {
        const before = new Date(`${ev.start_date}T00:00:00Z`);
        before.setUTCDate(before.getUTCDate() - 1);
        next.check_in = before.toISOString().slice(0, 10);
        next.check_out = ev.end_date;
      }
      return next;
    });
  }

  const save = useMutation({
    mutationFn: (input: Record<string, unknown>) => (block ? blocksApi.update(block.id, input) : blocksApi.create(input)),
    onSuccess: async (saved) => {
      await queryClient.invalidateQueries({ queryKey: ["room-blocks"] });
      await queryClient.invalidateQueries({ queryKey: ["hotels"] });
      await queryClient.invalidateQueries({ queryKey: ["dashboard"] });
      onDone(saved);
    },
  });

  function submit(e: FormEvent) {
    e.preventDefault();
    save.mutate({
      hotel_id: f.hotel_id,
      event_id: f.event_id,
      room_type: f.room_type.trim(),
      rooms: intOrNull(f.rooms),
      check_in: f.check_in,
      check_out: f.check_out,
      net_rate: f.net_rate.trim(),
      currency: f.currency,
      breakfast: f.breakfast,
      distance_km: orNull(f.distance_km),
      release_date: orNull(f.release_date),
      attrition_pct: intOrNull(f.attrition_pct) ?? 0,
      cancellation_terms: orNull(f.cancellation_terms),
      status: f.status,
      notes: orNull(f.notes),
    });
  }

  const fixed = Boolean(block);
  return (
    <form className="form" onSubmit={submit} data-testid="block-form">
      <ErrorMessage error={save.error} />
      <div className="form-grid">
        {!hotelId && !fixed && (
          <SelectInput label={t("hotels.hotel")} value={f.hotel_id} onChange={set("hotel_id")} required>
            <option value="">{t("hotels.choose_hotel")}</option>
            {hotels.data?.map((h) => (
              <option key={h.id} value={h.id}>
                {h.name} · {[h.city, h.state].filter(Boolean).join(", ")}
                {nearCity && h.city.toLowerCase() === nearCity.toLowerCase() ? ` · ${t("hotels.in_show_city")}` : ""}
                {h.is_demo ? ` · ${t("demo.badge")}` : ""}
              </option>
            ))}
          </SelectInput>
        )}
        {!eventId && !fixed && (
          <SelectInput label={t("hotels.event")} value={f.event_id} onChange={pickEvent} required>
            <option value="">{t("hotels.choose_event")}</option>
            {events.data?.map((ev) => (
              <option key={ev.id} value={ev.id}>
                {ev.name} · {formatDate(ev.start_date, lng)}
              </option>
            ))}
          </SelectInput>
        )}
        <TextInput label={t("hotels.room_type")} value={f.room_type} onChange={set("room_type")} required maxLength={100} placeholder={t("hotels.room_type_hint")} />
        <TextInput label={t("hotels.rooms")} type="number" min="1" max="10000" value={f.rooms} onChange={set("rooms")} required />
        <TextInput label={t("hotels.check_in")} type="date" value={f.check_in} onChange={set("check_in")} required />
        <TextInput label={t("hotels.check_out")} type="date" value={f.check_out} onChange={set("check_out")} required min={f.check_in || undefined} />
        <TextInput label={t("hotels.net_rate")} type="number" min="0" step="0.01" value={f.net_rate} onChange={set("net_rate")} required ltr hint={t("hotels.net_rate_hint")} />
        <SelectInput label={t("pipeline.currency")} value={f.currency} onChange={set("currency")}>
          {(CURRENCIES.includes(f.currency) ? CURRENCIES : [f.currency, ...CURRENCIES]).map((c) => (
            <option key={c} value={c}>
              {c}
            </option>
          ))}
        </SelectInput>
        <TextInput label={t("hotels.release_date")} type="date" value={f.release_date} onChange={set("release_date")} max={f.check_in || undefined} hint={t("hotels.release_hint")} />
        <TextInput label={t("hotels.attrition")} type="number" min="0" max="100" value={f.attrition_pct} onChange={set("attrition_pct")} hint={t("hotels.attrition_hint")} />
        <TextInput label={t("hotels.distance")} type="number" min="0" step="0.1" value={f.distance_km} onChange={set("distance_km")} ltr />
        <SelectInput label={t("common.status")} value={f.status} onChange={set("status")}>
          {BLOCK_STATUSES.map((s) => (
            <option key={s} value={s}>
              {t(`hotels.block_status.${s}`)}
            </option>
          ))}
        </SelectInput>
      </div>
      <label className="checkbox">
        <input type="checkbox" checked={f.breakfast} onChange={(e) => setF((cur) => ({ ...cur, breakfast: e.target.checked }))} />
        {t("hotels.breakfast")}
      </label>
      <TextArea label={t("hotels.cancellation")} value={f.cancellation_terms} onChange={set("cancellation_terms")} rows={2} />
      <TextArea label={t("common.notes")} value={f.notes} onChange={set("notes")} rows={2} />
      <div className="form-actions">
        <button type="button" className="button" onClick={onCancel}>
          {t("common.cancel")}
        </button>
        <button type="submit" className="button button-primary" disabled={save.isPending}>
          {save.isPending ? t("common.saving") : t("common.save")}
        </button>
      </div>
    </form>
  );
}
