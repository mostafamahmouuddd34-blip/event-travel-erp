import { useState, type FormEvent } from "react";
import { useMutation, useQueryClient } from "@tanstack/react-query";
import { useTranslation } from "react-i18next";
import { eventsApi, type TradeEvent } from "../../api/sales";
import { ErrorMessage, useLang } from "../../components/ui";
import { intOrNull, orNull, TextArea, TextInput } from "../../components/inputs";
import { CountrySelect } from "../sales/shared";

export function EventForm({
  event,
  onDone,
  onCancel,
}: {
  event: TradeEvent | null;
  onDone: (saved: TradeEvent) => void;
  onCancel: () => void;
}) {
  const { t } = useTranslation();
  const lng = useLang();
  const queryClient = useQueryClient();
  const [f, setF] = useState({
    name: event?.name ?? "",
    industry: event?.industry ?? "",
    city: event?.city ?? "",
    country: event?.country ?? "",
    venue: event?.venue ?? "",
    start_date: event?.start_date ?? "",
    end_date: event?.end_date ?? "",
    website: event?.website ?? "",
    organizer: event?.organizer ?? "",
    expected_visitors: event?.expected_visitors?.toString() ?? "",
    expected_exhibitors: event?.expected_exhibitors?.toString() ?? "",
    notes: event?.notes ?? "",
  });
  const set = (key: keyof typeof f) => (value: string) => setF((cur) => ({ ...cur, [key]: value }));

  const save = useMutation({
    mutationFn: (input: Record<string, unknown>) => (event ? eventsApi.update(event.id, input) : eventsApi.create(input)),
    onSuccess: async (saved) => {
      await queryClient.invalidateQueries({ queryKey: ["events"] });
      await queryClient.invalidateQueries({ queryKey: ["dashboard"] });
      onDone(saved);
    },
  });

  function submit(e: FormEvent) {
    e.preventDefault();
    save.mutate({
      name: f.name.trim(),
      industry: orNull(f.industry),
      city: f.city.trim(),
      country: f.country,
      venue: orNull(f.venue),
      start_date: f.start_date,
      end_date: f.end_date,
      website: orNull(f.website),
      organizer: orNull(f.organizer),
      expected_visitors: intOrNull(f.expected_visitors),
      expected_exhibitors: intOrNull(f.expected_exhibitors),
      notes: orNull(f.notes),
    });
  }

  return (
    <form className="form" onSubmit={submit} data-testid="event-form">
      <ErrorMessage error={save.error} />
      <div className="form-grid">
        <TextInput label={t("events.name")} value={f.name} onChange={set("name")} required />
        <TextInput label={t("events.industry")} value={f.industry} onChange={set("industry")} maxLength={100} />
        <TextInput label={t("events.city")} value={f.city} onChange={set("city")} required maxLength={100} />
        <CountrySelect label={t("events.country")} value={f.country} onChange={set("country")} required lng={lng} />
        <TextInput label={t("events.venue")} value={f.venue} onChange={set("venue")} />
        <TextInput label={t("events.organizer")} value={f.organizer} onChange={set("organizer")} />
        <TextInput label={t("events.start_date")} type="date" value={f.start_date} onChange={set("start_date")} required />
        <TextInput label={t("events.end_date")} type="date" value={f.end_date} onChange={set("end_date")} required min={f.start_date || undefined} />
        <TextInput label={t("events.website")} value={f.website} onChange={set("website")} ltr maxLength={300} />
        <TextInput label={t("events.expected_visitors")} type="number" min="0" value={f.expected_visitors} onChange={set("expected_visitors")} />
        <TextInput label={t("events.expected_exhibitors")} type="number" min="0" value={f.expected_exhibitors} onChange={set("expected_exhibitors")} />
      </div>
      <TextArea label={t("common.notes")} value={f.notes} onChange={set("notes")} />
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
