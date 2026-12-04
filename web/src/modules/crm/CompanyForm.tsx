import { useState, type FormEvent } from "react";
import { useMutation, useQueryClient } from "@tanstack/react-query";
import { useTranslation } from "react-i18next";
import { crmApi, type Company, type Contact } from "../../api/sales";
import { useAuth } from "../../auth/AuthProvider";
import { can } from "../../auth/permissions";
import { ErrorMessage, useLang } from "../../components/ui";
import { orNull, SelectInput, TextArea, TextInput } from "../../components/inputs";
import { CountrySelect, useAssignees } from "../sales/shared";

export function CompanyForm({
  company,
  onDone,
  onCancel,
}: {
  company: Company | null;
  onDone: (saved: Company) => void;
  onCancel: () => void;
}) {
  const { t } = useTranslation();
  const lng = useLang();
  const { me } = useAuth();
  const queryClient = useQueryClient();
  const mayReassign = can(me, "crm.write", "team");
  const assignees = useAssignees("crm", mayReassign);
  const [f, setF] = useState({
    name: company?.name ?? "",
    industry: company?.industry ?? "",
    country: company?.country ?? "",
    city: company?.city ?? "",
    website: company?.website ?? "",
    phone: company?.phone ?? "",
    email: company?.email ?? "",
    notes: company?.notes ?? "",
    owner_id: company?.owner.id ?? me?.id ?? "",
  });
  const set = (key: keyof typeof f) => (value: string) => setF((cur) => ({ ...cur, [key]: value }));

  const save = useMutation({
    mutationFn: (input: Record<string, unknown>) => (company ? crmApi.update(company.id, input) : crmApi.create(input)),
    onSuccess: async (saved) => {
      await queryClient.invalidateQueries({ queryKey: ["companies"] });
      onDone(saved);
    },
  });

  function submit(e: FormEvent) {
    e.preventDefault();
    const input: Record<string, unknown> = {
      name: f.name.trim(),
      industry: orNull(f.industry),
      country: orNull(f.country),
      city: orNull(f.city),
      website: orNull(f.website),
      phone: orNull(f.phone),
      email: orNull(f.email),
      notes: orNull(f.notes),
    };
    if (mayReassign) input.owner_id = f.owner_id;
    save.mutate(input);
  }

  return (
    <form className="form" onSubmit={submit} data-testid="company-form">
      <ErrorMessage error={save.error} />
      <div className="form-grid">
        <TextInput label={t("crm.company_name")} value={f.name} onChange={set("name")} required />
        <TextInput label={t("common.industry")} value={f.industry} onChange={set("industry")} maxLength={100} />
        <CountrySelect label={t("common.country")} value={f.country} onChange={set("country")} lng={lng} />
        <TextInput label={t("common.city")} value={f.city} onChange={set("city")} maxLength={100} />
        <TextInput label={t("common.website")} value={f.website} onChange={set("website")} ltr maxLength={300} />
        <TextInput label={t("common.phone")} type="tel" value={f.phone} onChange={set("phone")} ltr maxLength={40} />
        <TextInput label={t("common.email")} type="email" value={f.email} onChange={set("email")} ltr maxLength={254} />
        {mayReassign && (
          <SelectInput label={t("crm.account_owner")} value={f.owner_id} onChange={set("owner_id")}>
            {assignees.data?.map((a) => (
              <option key={a.id} value={a.id}>
                {a.full_name}
              </option>
            ))}
            {company && !assignees.data?.some((a) => a.id === company.owner.id) && (
              <option value={company.owner.id}>{company.owner.full_name}</option>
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

export function ContactForm({
  companyId,
  contact,
  onDone,
  onCancel,
}: {
  companyId: string;
  contact: Contact | null;
  onDone: (saved: Contact) => void;
  onCancel: () => void;
}) {
  const { t } = useTranslation();
  const [f, setF] = useState({
    full_name: contact?.full_name ?? "",
    job_title: contact?.job_title ?? "",
    email: contact?.email ?? "",
    phone: contact?.phone ?? "",
    locale: contact?.locale ?? "en",
    notes: contact?.notes ?? "",
  });
  const [primary, setPrimary] = useState(contact?.is_primary ?? false);
  const set = (key: keyof typeof f) => (value: string) => setF((cur) => ({ ...cur, [key]: value }));
  const save = useMutation({
    mutationFn: (input: Record<string, unknown>) =>
      contact ? crmApi.updateContact(contact.id, input) : crmApi.addContact(companyId, input),
    onSuccess: onDone,
  });

  function submit(e: FormEvent) {
    e.preventDefault();
    save.mutate({
      full_name: f.full_name.trim(),
      job_title: orNull(f.job_title),
      email: orNull(f.email),
      phone: orNull(f.phone),
      locale: f.locale,
      notes: orNull(f.notes),
      is_primary: primary,
    });
  }

  return (
    <form className="form" onSubmit={submit} data-testid="contact-form">
      <ErrorMessage error={save.error} />
      <div className="form-grid">
        <TextInput label={t("crm.contact_name")} value={f.full_name} onChange={set("full_name")} required />
        <TextInput label={t("crm.job_title")} value={f.job_title} onChange={set("job_title")} maxLength={100} />
        <TextInput label={t("common.email")} type="email" value={f.email} onChange={set("email")} ltr maxLength={254} />
        <TextInput label={t("common.phone")} type="tel" value={f.phone} onChange={set("phone")} ltr maxLength={40} />
        <SelectInput label={t("crm.preferred_language")} value={f.locale} onChange={set("locale")}>
          <option value="en">English</option>
          <option value="ar">العربية</option>
        </SelectInput>
      </div>
      <TextArea label={t("common.notes")} value={f.notes} onChange={set("notes")} rows={2} />
      <label className="checkbox">
        <input type="checkbox" checked={primary} onChange={(e) => setPrimary(e.target.checked)} />
        {t("crm.primary_contact")}
      </label>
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
