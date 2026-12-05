// Small pieces shared by the events, leads, CRM and pipeline screens.
import { useQuery } from "@tanstack/react-query";
import { useTranslation } from "react-i18next";
import { leadsApi, type EventStatus, type LeadStatus, type Stage } from "../../api/sales";
import { Badge } from "../../components/ui";
import { SelectInput } from "../../components/inputs";
import { countryName } from "../../i18n/format";
import type { Locale } from "../../api/types";

export function StageBadge({ stage }: { stage: Stage }) {
  const { t } = useTranslation();
  const tone = stage === "won" ? "good" : stage === "lost" ? "warn" : "scope";
  return <Badge tone={tone}>{t(`sales.stages.${stage}`)}</Badge>;
}

export function LeadStatusBadge({ status }: { status: LeadStatus }) {
  const { t } = useTranslation();
  const tone = status === "converted" || status === "qualified" ? "good" : status === "disqualified" ? "warn" : "neutral";
  return <Badge tone={tone}>{t(`sales.lead_status.${status}`)}</Badge>;
}

export function EventStatusBadge({ status }: { status: EventStatus }) {
  const { t } = useTranslation();
  const tone = status === "approved" ? "good" : status === "draft" ? "warn" : "neutral";
  return <Badge tone={tone}>{t(`sales.event_status.${status}`)}</Badge>;
}

// Common ISO country codes for the agency's markets first; any other code can be typed.
const COUNTRIES = [
  "US", "AE", "SA", "EG", "QA", "KW", "BH", "OM", "JO", "MA", "TR", "GB", "DE", "FR", "IT", "ES", "NL",
  "CH", "AT", "BE", "SE", "PL", "CN", "HK", "SG", "JP", "KR", "IN", "TH", "MY", "AU", "CA", "MX", "BR", "ZA",
];

export function CountrySelect({
  label,
  value,
  onChange,
  required,
  lng,
}: {
  label: string;
  value: string;
  onChange: (value: string) => void;
  required?: boolean;
  lng: Locale;
}) {
  const { t } = useTranslation();
  const codes = value && !COUNTRIES.includes(value) ? [value, ...COUNTRIES] : COUNTRIES;
  const sorted = [...codes].sort((a, b) => countryName(a, lng).localeCompare(countryName(b, lng), lng));
  return (
    <SelectInput label={label} value={value} onChange={onChange} required={required}>
      <option value="">{t("common.none")}</option>
      {sorted.map((c) => (
        <option key={c} value={c}>
          {countryName(c, lng)}
        </option>
      ))}
    </SelectInput>
  );
}

export const CURRENCIES = ["USD", "EUR", "GBP", "AED", "SAR", "EGP", "QAR", "KWD", "TRY", "CNY"];

// People the signed-in user may give a record to, from the server's assignees list.
export function useAssignees(module: "leads" | "crm" | "pipeline" | "bookings", enabled = true) {
  return useQuery({
    queryKey: ["assignees", module],
    queryFn: () => leadsApi.assignees(module),
    enabled,
    staleTime: 5 * 60_000,
  });
}

// Today as YYYY-MM-DD in the viewer's own calendar.
export function todayIso(): string {
  const d = new Date();
  return `${d.getFullYear()}-${String(d.getMonth() + 1).padStart(2, "0")}-${String(d.getDate()).padStart(2, "0")}`;
}
