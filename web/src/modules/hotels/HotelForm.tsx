import { useState, type FormEvent } from "react";
import { useMutation, useQueryClient } from "@tanstack/react-query";
import { useTranslation } from "react-i18next";
import { hotelsApi, type Hotel } from "../../api/hotels";
import { ErrorMessage, useLang } from "../../components/ui";
import { intOrNull, orNull, SelectInput, TextArea, TextInput } from "../../components/inputs";
import { CountrySelect } from "../sales/shared";

export function HotelForm({ hotel, onDone, onCancel }: { hotel: Hotel | null; onDone: (saved: Hotel) => void; onCancel: () => void }) {
  const { t } = useTranslation();
  const lng = useLang();
  const queryClient = useQueryClient();
  const [f, setF] = useState({
    name: hotel?.name ?? "",
    city: hotel?.city ?? "",
    country: hotel?.country ?? "",
    address: hotel?.address ?? "",
    stars: hotel?.stars?.toString() ?? "",
    contact_name: hotel?.contact_name ?? "",
    email: hotel?.email ?? "",
    phone: hotel?.phone ?? "",
    website: hotel?.website ?? "",
    notes: hotel?.notes ?? "",
    active: hotel?.active ?? true,
  });
  const set = (key: keyof typeof f) => (value: string) => setF((cur) => ({ ...cur, [key]: value }));

  const save = useMutation({
    mutationFn: (input: Record<string, unknown>) => (hotel ? hotelsApi.update(hotel.id, input) : hotelsApi.create(input)),
    onSuccess: async (saved) => {
      await queryClient.invalidateQueries({ queryKey: ["hotels"] });
      onDone(saved);
    },
  });

  function submit(e: FormEvent) {
    e.preventDefault();
    save.mutate({
      name: f.name.trim(),
      city: f.city.trim(),
      country: f.country,
      address: orNull(f.address),
      stars: intOrNull(f.stars),
      contact_name: orNull(f.contact_name),
      email: orNull(f.email),
      phone: orNull(f.phone),
      website: orNull(f.website),
      notes: orNull(f.notes),
      active: f.active,
    });
  }

  return (
    <form className="form" onSubmit={submit} data-testid="hotel-form">
      <ErrorMessage error={save.error} />
      <div className="form-grid">
        <TextInput label={t("hotels.name")} value={f.name} onChange={set("name")} required />
        <TextInput label={t("common.city")} value={f.city} onChange={set("city")} required maxLength={100} />
        <CountrySelect label={t("common.country")} value={f.country} onChange={set("country")} required lng={lng} />
        <SelectInput label={t("hotels.stars")} value={f.stars} onChange={set("stars")}>
          <option value="">{t("common.none")}</option>
          {[1, 2, 3, 4, 5].map((n) => (
            <option key={n} value={n}>
              {"★".repeat(n)}
            </option>
          ))}
        </SelectInput>
        <TextInput label={t("hotels.address")} value={f.address} onChange={set("address")} maxLength={300} />
        <TextInput label={t("hotels.contact_name")} value={f.contact_name} onChange={set("contact_name")} />
        <TextInput label={t("common.email")} type="email" value={f.email} onChange={set("email")} ltr maxLength={254} />
        <TextInput label={t("common.phone")} type="tel" value={f.phone} onChange={set("phone")} ltr maxLength={40} />
        <TextInput label={t("common.website")} type="url" value={f.website} onChange={set("website")} ltr maxLength={300} placeholder="https://" />
      </div>
      <TextArea label={t("common.notes")} value={f.notes} onChange={set("notes")} />
      {hotel && (
        <label className="checkbox">
          <input type="checkbox" checked={f.active} onChange={(e) => setF((cur) => ({ ...cur, active: e.target.checked }))} />
          {t("hotels.active")}
        </label>
      )}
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
