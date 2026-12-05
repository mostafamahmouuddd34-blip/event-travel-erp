import { useNavigate } from "react-router-dom";
import { useMutation, useQuery } from "@tanstack/react-query";
import { useTranslation } from "react-i18next";
import { quotesApi } from "../../api/hotels";
import type { Opportunity } from "../../api/sales";
import { useAuth } from "../../auth/AuthProvider";
import { can } from "../../auth/permissions";
import { Card, ErrorMessage } from "../../components/ui";
import { QuotesTable } from "./QuotesPage";

// The quotes on one deal, and the button that starts a new one in the deal's currency.
export function DealQuotes({ deal }: { deal: Opportunity }) {
  const { t } = useTranslation();
  const { me } = useAuth();
  const navigate = useNavigate();
  const quotes = useQuery({ queryKey: ["quotes", { deal: deal.id }], queryFn: () => quotesApi.list({ opportunity_id: deal.id }) });
  const closed = deal.stage === "won" || deal.stage === "lost";
  const create = useMutation({
    mutationFn: () => quotesApi.create({ opportunity_id: deal.id, currency: deal.currency }),
    onSuccess: (q) => navigate(`/quotes/${q.id}`),
  });
  return (
    <Card
      title={t("quotes.title")}
      action={
        can(me, "packages.create") &&
        !closed && (
          <button type="button" className="button button-small button-primary" disabled={create.isPending} onClick={() => create.mutate()}>
            {t("quotes.new")}
          </button>
        )
      }
      testId="deal-quotes"
    >
      <ErrorMessage error={quotes.error ?? create.error} />
      {quotes.isPending ? <p role="status">{t("common.loading")}</p> : <QuotesTable quotes={quotes.data ?? []} />}
    </Card>
  );
}
