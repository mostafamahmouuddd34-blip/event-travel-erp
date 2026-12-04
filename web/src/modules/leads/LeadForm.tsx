import { useState, type FormEvent } from "react";
import { useMutation, useQuery, useQueryClient } from "@tanstack/react-query";
import { useTranslation } from "react-i18next";
import { eventsApi, LEAD_SOURCES, leadsApi, type EventRef, type Lead } from "../../api/sales";
import { useAuth } from "../../auth/AuthProvider";
import { can } from "../../auth/permissions";
import { ErrorMessage, useLang } from "../../components/ui";
import { orNull, SelectInput, TextArea, TextInput } from "../../components/inputs";
import { formatDate } from "../../i18n/format";
import { CountrySelect, useAssignees } from "../sales/shared";

const UNASSIGNED = "__pool__";

export function LeadForm({
  lead,
  defaultEventId,
  onDone,
  onCancel,
}: {
  lead: Lead | null;
  defaultEventId?: string;
  onDone: (saved: Lead) => void;
  onCancel: () => void;
}) {
  const { t } = useTranslation();
  const lng = useLang();
  const { me } = useAuth();
  const queryClient = useQueryClient();
  const events = useQuery({ queryKey: ["events", "for-leads"], queryFn: () => eventsApi.list({ upcoming: 1 }) });

  // Who the new lead goes to: yourself, a teammate (with leads.assign), or the unassigned
  // pool (with leads.assign, or researchers who fill the pool for all of sales).
  const mayAssign = can(me, "leads.assign");
  const mayPool = mayAssign || can(me, "leads.write", "all");
  const assignees = useAssignees("leads", !lead && mayAssign);

  const [f, setF] = useState({
    company_name: lead?.company_name ?? "",
    contact_name: lead?.contact_name ?? "",
    contact_title: lead?.contact_title ?? "",
    contact_email: lead?.contact_email ?? "",
    contact_phone: lead?.contact_phone ?? "",
    country: lead?.country ?? "",
    industry: lead?.industry ?? "",
    website: lead?.website ?? "",
    event_id: lead?.event?.id ?? defaultEventId ?? "",
    source: lead?.source ?? "research",
    notes: lead?.notes ?? "",
    owner: mayPool && !mayAssign ? UNASSIGNED : (me?.id ?? ""),
  });
  const set = (key: keyof typeof f) => (value: string) => setF((cur) => ({ ...cur, [key]: value }));

  const save = useMutation({
    mutationFn: (input: Record<string, unknown>) => (lead ? leadsApi.update(lead.id, input) : leadsApi.create(input)),
    onSuccess: async (saved) => {
      await queryClient.invalidateQueries({ queryKey: ["leads"] });
      await queryClient.invalidateQueries({ queryKey: ["dashboard"] });
      onDone(saved);
    },
  });

  function submit(e: FormEvent) {
    e.preventDefault();
    const input: Record<string, unknown> = {
      company_name: f.company_name.trim(),
      contact_name: orNull(f.contact_name),
      contact_title: orNull(f.contact_title),
      contact_email: orNull(f.contact_email),
      contact_phone: orNull(f.contact_phone),
      country: orNull(f.country),
      industry: orNull(f.industry),
      website: orNull(f.website),
      event_id: orNull(f.event_id),
      source: f.source,
      notes: orNull(f.notes),
    };
    if (!lead) input.owner_id = f.owner === UNASSIGNED ? null : f.owner;
    save.mutate(input);
  }

  // Keep the lead's current event selectable even when it is no longer upcoming.
  const eventOptions: EventRef[] = (events.data ?? []).map(({ id, name, start_date, city }) => ({ id, name, start_date, city }));
  if (lead?.event && !eventOptions.some((e) => e.id === lead.event?.id)) {
    eventOptions.unshift(lead.event);
  }

  return (
    <form className="form" onSubmit={submit} data-testid="lead-form">
      <ErrorMessage error={save.error} />
      <div className="form-grid">
        <TextInput label={t("leads.company")} value={f.company_name} onChange={set("company_name")} required />
        <SelectInput label={t("leads.event")} value={f.event_id} onChange={set("event_id")}>
          <option value="">{t("leads.no_event")}</option>
          {eventOptions.map((ev) => (
            <option key={ev.id} value={ev.id}>
              {ev.name} · {formatDate(ev.start_date, lng)}
            </option>
          ))}
        </SelectInput>
        <TextInput label={t("leads.contact_name")} value={f.contact_name} onChange={set("contact_name")} />
        <TextInput label={t("leads.contact_title")} value={f.contact_title} onChange={set("contact_title")} maxLength={100} />
        <TextInput label={t("common.email")} type="email" value={f.contact_email} onChange={set("contact_email")} ltr maxLength={254} />
        <TextInput label={t("common.phone")} type="tel" value={f.contact_phone} onChange={set("contact_phone")} ltr maxLength={40} />
        <CountrySelect label={t("common.country")} value={f.country} onChange={set("country")} lng={lng} />
        <TextInput label={t("common.industry")} value={f.industry} onChange={set("industry")} maxLength={100} />
        <TextInput label={t("common.website")} value={f.website} onChange={set("website")} ltr maxLength={300} />
        <SelectInput label={t("leads.source")} value={f.source} onChange={set("source")}>
          {LEAD_SOURCES.map((s) => (
            <option key={s} value={s}>
              {t(`sales.sources.${s}`)}
            </option>
          ))}
        </SelectInput>
        {!lead && (mayAssign || mayPool) && (
          <SelectInput label={t("leads.owner")} value={f.owner} onChange={set("owner")}>
            {mayPool && <option value={UNASSIGNED}>{t("leads.pool")}</option>}
            <option value={me?.id}>{t("leads.me")}</option>
            {assignees.data
              ?.filter((a) => a.id !== me?.id)
              .map((a) => (
                <option key={a.id} value={a.id}>
                  {a.full_name}
                </option>
              ))}
          </SelectInput>
        )}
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
