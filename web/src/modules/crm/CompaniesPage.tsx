import { useState } from "react";
import { Link, useNavigate } from "react-router-dom";
import { keepPreviousData, useQuery } from "@tanstack/react-query";
import { useTranslation } from "react-i18next";
import { crmApi } from "../../api/sales";
import { useAuth } from "../../auth/AuthProvider";
import { can } from "../../auth/permissions";
import { Card, Dialog, ErrorMessage, PageHeader, useLang } from "../../components/ui";
import { countryName, formatNumber } from "../../i18n/format";
import { CompanyForm } from "./CompanyForm";

export function CompaniesPage() {
  const { t } = useTranslation();
  const lng = useLang();
  const { me } = useAuth();
  const navigate = useNavigate();
  const canCreate = can(me, "crm.create");
  const [search, setSearch] = useState("");
  const [mine, setMine] = useState(false);
  const [creating, setCreating] = useState(false);

  const companies = useQuery({
    queryKey: ["companies", { search, mine }],
    queryFn: () => crmApi.list({ q: search, owner: mine ? "me" : "" }),
    placeholderData: keepPreviousData,
  });

  return (
    <div>
      <PageHeader
        title={t("crm.title")}
        subtitle={t("crm.subtitle")}
        action={
          canCreate && (
            <button type="button" className="button button-primary" onClick={() => setCreating(true)}>
              {t("crm.add")}
            </button>
          )
        }
      />
      <Card>
        <div className="toolbar">
          <input
            type="search"
            placeholder={t("crm.search_placeholder")}
            aria-label={t("common.search")}
            value={search}
            onChange={(e) => setSearch(e.target.value)}
          />
          <label className="checkbox inline-check">
            <input type="checkbox" checked={mine} onChange={(e) => setMine(e.target.checked)} />
            {t("crm.mine_only")}
          </label>
          <span className="muted small toolbar-count">{t("crm.count", { count: companies.data?.length ?? 0 })}</span>
        </div>
        <ErrorMessage error={companies.error} />
        {companies.isPending ? (
          <p role="status">{t("common.loading")}</p>
        ) : (
          <div className="table-wrap">
            <table className="table" data-testid="companies-table">
              <thead>
                <tr>
                  <th scope="col">{t("crm.company_name")}</th>
                  <th scope="col">{t("crm.primary_contact")}</th>
                  <th scope="col">{t("common.country")}</th>
                  <th scope="col">{t("crm.open_deals")}</th>
                  <th scope="col">{t("crm.account_owner")}</th>
                </tr>
              </thead>
              <tbody>
                {companies.data?.map((c) => (
                  <tr key={c.id}>
                    <td>
                      <Link className="cell-primary" to={`/companies/${c.id}`}>
                        {c.name}
                      </Link>
                      <div className="muted small">{c.industry ?? ""}</div>
                    </td>
                    <td>
                      {c.primary_contact?.full_name ?? "—"}
                      {c.primary_contact?.email && (
                        <div className="muted small" dir="ltr">
                          {c.primary_contact.email}
                        </div>
                      )}
                    </td>
                    <td>{[c.city, c.country && countryName(c.country, lng)].filter(Boolean).join(", ") || "—"}</td>
                    <td>{formatNumber(c.open_opportunities, lng)}</td>
                    <td>{c.owner.full_name}</td>
                  </tr>
                ))}
              </tbody>
            </table>
            {companies.data?.length === 0 && <p className="muted empty-row">{t("crm.empty")}</p>}
          </div>
        )}
      </Card>

      <Dialog open={creating} title={t("crm.create_title")} onClose={() => setCreating(false)}>
        {creating && (
          <CompanyForm
            company={null}
            onCancel={() => setCreating(false)}
            onDone={(saved) => {
              setCreating(false);
              navigate(`/companies/${saved.id}`);
            }}
          />
        )}
      </Dialog>
    </div>
  );
}
