import { useState, type FormEvent } from "react";
import { useMutation, useQuery, useQueryClient } from "@tanstack/react-query";
import { useTranslation } from "react-i18next";
import { crmApi, eventsApi, pipelineApi, type Contact, type EventRef, type Opportunity } from "../../api/sales";
import { useAuth } from "../../auth/AuthProvider";
import { can } from "../../auth/permissions";
import { ErrorMessage, useLang } from "../../components/ui";
import { intOrNull, orNull, SelectInput, TextArea, TextInput } from "../../components/inputs";
import { formatDate } from "../../i18n/format";
import { CURRENCIES, useAssignees } from "../sales/shared";

export function OpportunityForm({
  opportunity,
  company,
  onDone,
  onCancel,
}: {
  opportunity: Opportunity | null;
  // Fixed company when the deal is opened from a company page.
  company?: { id: string; name: string; contacts: Contact[] };
  onDone: (saved: Opportunity) => void;
  onCancel: () => void;
}) {
  const { t } = useTranslation();
  const lng = useLang();
  const { me } = useAuth();
  const queryClient = useQueryClient();
  const mayReassign = can(me, "pipeline.write", "team");
  const assignees = useAssignees("pipeline", mayReassign);

  const [f, setF] = useState({
    title: opportunity?.title ?? "",
    company_id: opportunity?.company.id ?? company?.id ?? "",
    contact_id: opportunity?.contact?.id ?? "",
    event_id: opportunity?.event?.id ?? "",
    estimated_value: opportunity ? String(Number(opportunity.estimated_value)) : "",
    currency: opportunity?.currency ?? "USD",
    rooms: opportunity?.rooms?.toString() ?? "",
    nights: opportunity?.nights?.toString() ?? "",
    expected_close: opportunity?.expected_close ?? "",
    notes: opportunity?.notes ?? "",
    owner_id: opportunity?.owner.id ?? me?.id ?? "",
  });
  const set = (key: keyof typeof f) => (value: string) => setF((cur) => ({ ...cur, [key]: value }));

  const companies = useQuery({ queryKey: ["companies", "picker"], queryFn: () => crmApi.list({ limit: 500 }), enabled: !company });
  const selected = useQuery({
    queryKey: ["companies", "detail", f.company_id],
    queryFn: () => crmApi.get(f.company_id),
    enabled: !company && f.company_id !== "",
  });
  const contacts = company?.contacts ?? selected.data?.contacts ?? [];
  const events = useQuery({ queryKey: ["events", "for-deals"], queryFn: () => eventsApi.list({ upcoming: 1 }) });
  const eventOptions: EventRef[] = (events.data ?? []).map(({ id, name, start_date, city }) => ({ id, name, start_date, city }));
  if (opportunity?.event && !eventOptions.some((e) => e.id === opportunity.event?.id)) eventOptions.unshift(opportunity.event);

  const save = useMutation({
    mutationFn: (input: Record<string, unknown>) =>
      opportunity ? pipelineApi.update(opportunity.id, input) : pipelineApi.create(input),
    onSuccess: async (saved) => {
      await queryClient.invalidateQueries({ queryKey: ["opportunities"] });
      await queryClient.invalidateQueries({ queryKey: ["pipeline-summary"] });
      await queryClient.invalidateQueries({ queryKey: ["dashboard"] });
      onDone(saved);
    },
  });

  function submit(e: FormEvent) {
    e.preventDefault();
    const input: Record<string, unknown> = {
      title: f.title.trim(),
      company_id: f.company_id,
      contact_id: orNull(f.contact_id),
      event_id: orNull(f.event_id),
      estimated_value: f.estimated_value.trim() || "0",
      currency: f.currency,
      rooms: intOrNull(f.rooms),
      nights: intOrNull(f.nights),
      expected_close: orNull(f.expected_close),
      notes: orNull(f.notes),
    };
    if (mayReassign) input.owner_id = f.owner_id;
    save.mutate(input);
  }

  return (
    <form className="form" onSubmit={submit} data-testid="opportunity-form">
      <ErrorMessage error={save.error} />
      <div className="form-grid">
        <TextInput label={t("pipeline.deal_title")} value={f.title} onChange={set("title")} required />
        {company ? (
          <TextInput label={t("pipeline.company")} value={company.name} onChange={() => undefined} disabled />
        ) : (
          <SelectInput
            label={t("pipeline.company")}
            value={f.company_id}
            required
            onChange={(v) => setF((cur) => ({ ...cur, company_id: v, contact_id: "" }))}
          >
            <option value="">{t("pipeline.choose_company")}</option>
            {companies.data?.map((c) => (
              <option key={c.id} value={c.id}>
                {c.name}
              </option>
            ))}
          </SelectInput>
        )}
        <SelectInput label={t("pipeline.contact")} value={f.contact_id} onChange={set("contact_id")}>
          <option value="">{t("common.none")}</option>
          {contacts.map((p) => (
            <option key={p.id} value={p.id}>
              {p.full_name}
            </option>
          ))}
        </SelectInput>
        <SelectInput label={t("pipeline.event")} value={f.event_id} onChange={set("event_id")}>
          <option value="">{t("leads.no_event")}</option>
          {eventOptions.map((ev) => (
            <option key={ev.id} value={ev.id}>
              {ev.name} · {formatDate(ev.start_date, lng)}
            </option>
          ))}
        </SelectInput>
        <TextInput label={t("pipeline.value")} type="number" min="0" step="0.01" value={f.estimated_value} onChange={set("estimated_value")} ltr />
        <SelectInput label={t("pipeline.currency")} value={f.currency} onChange={set("currency")}>
          {(CURRENCIES.includes(f.currency) ? CURRENCIES : [f.currency, ...CURRENCIES]).map((c) => (
            <option key={c} value={c}>
              {c}
            </option>
          ))}
        </SelectInput>
        <TextInput label={t("pipeline.rooms")} type="number" min="0" value={f.rooms} onChange={set("rooms")} />
        <TextInput label={t("pipeline.nights")} type="number" min="0" max="365" value={f.nights} onChange={set("nights")} />
        <TextInput label={t("pipeline.expected_close")} type="date" value={f.expected_close} onChange={set("expected_close")} />
        {mayReassign && (
          <SelectInput label={t("pipeline.owner")} value={f.owner_id} onChange={set("owner_id")}>
            {assignees.data?.map((a) => (
              <option key={a.id} value={a.id}>
                {a.full_name}
              </option>
            ))}
            {opportunity && !assignees.data?.some((a) => a.id === opportunity.owner.id) && (
              <option value={opportunity.owner.id}>{opportunity.owner.full_name}</option>
            )}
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
