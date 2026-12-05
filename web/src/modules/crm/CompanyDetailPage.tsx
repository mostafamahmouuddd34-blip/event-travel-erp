import { useState } from "react";
import { Link, useParams } from "react-router-dom";
import { useQuery, useQueryClient } from "@tanstack/react-query";
import { useTranslation } from "react-i18next";
import { crmApi, type Contact } from "../../api/sales";
import { useAuth } from "../../auth/AuthProvider";
import { can } from "../../auth/permissions";
import { Badge, Card, Dialog, ErrorMessage, Notice, PageHeader, useLang } from "../../components/ui";
import { countryName, formatDate, formatMoney } from "../../i18n/format";
import { Timeline } from "../activities/Timeline";
import { OpportunityForm } from "../pipeline/OpportunityForm";
import { StageBadge } from "../sales/shared";
import { CompanyForm, ContactForm } from "./CompanyForm";

export function CompanyDetailPage() {
  const { id = "" } = useParams();
  const { t } = useTranslation();
  const lng = useLang();
  const { me } = useAuth();
  const queryClient = useQueryClient();
  const key = ["companies", "detail", id];
  const company = useQuery({ queryKey: key, queryFn: () => crmApi.get(id) });
  const [editing, setEditing] = useState(false);
  const [contact, setContact] = useState<Contact | "new" | null>(null);
  const [newDeal, setNewDeal] = useState(false);
  const [notice, setNotice] = useState<string | null>(null);
  const canWrite = can(me, "crm.write");

  const refresh = async () => {
    await queryClient.invalidateQueries({ queryKey: ["companies"] });
  };

  if (company.isPending) return <p role="status">{t("common.loading")}</p>;
  if (company.error) return <ErrorMessage error={company.error} />;
  const c = company.data;

  return (
    <div>
      <p className="breadcrumb">
        <Link to="/companies">← {t("crm.title")}</Link>
      </p>
      <PageHeader
        title={c.name}
        subtitle={[c.industry, [c.city, c.country && countryName(c.country, lng)].filter(Boolean).join(", ")].filter(Boolean).join(" · ")}
        action={
          canWrite && (
            <button type="button" className="button" onClick={() => setEditing(true)}>
              {t("common.edit")}
            </button>
          )
        }
      />
      {notice && <Notice>{notice}</Notice>}

      <div className="grid detail-grid">
        <div className="grid">
          <Card
            title={t("crm.contacts")}
            testId="contacts"
            action={
              canWrite && (
                <button type="button" className="button button-small" onClick={() => setContact("new")}>
                  {t("crm.add_contact")}
                </button>
              )
            }
          >
            {c.contacts?.length === 0 ? (
              <p className="muted">{t("crm.no_contacts")}</p>
            ) : (
              <ul className="simple-list">
                {c.contacts?.map((p) => (
                  <li key={p.id}>
                    <div>
                      <div className="cell-primary">
                        {p.full_name} {p.is_primary && <Badge tone="scope">{t("crm.primary")}</Badge>}
                      </div>
                      <div className="muted small">
                        {[p.job_title, p.locale === "ar" ? "العربية" : "English"].filter(Boolean).join(" · ")}
                      </div>
                      <div className="small contact-links" dir="ltr">
                        {p.email && <a href={`mailto:${p.email}`}>{p.email}</a>}
                        {p.phone && <a href={`tel:${p.phone}`}>{p.phone}</a>}
                      </div>
                    </div>
                    {canWrite && (
                      <button type="button" className="button button-small" onClick={() => setContact(p)} aria-label={`${t("common.edit")} ${p.full_name}`}>
                        {t("common.edit")}
                      </button>
                    )}
                  </li>
                ))}
              </ul>
            )}
          </Card>
          <Timeline entityType="company" entityId={c.id} canWrite={canWrite} />
        </div>

        <div className="grid">
          <Card title={t("crm.about")}>
            <dl className="facts">
              <dt>{t("crm.account_owner")}</dt>
              <dd>{c.owner.full_name}</dd>
              <dt>{t("common.website")}</dt>
              <dd dir="ltr" className="ltr-value">{c.website ? <a href={c.website} target="_blank" rel="noreferrer noopener">{c.website.replace(/^https?:\/\//, "")}</a> : "—"}</dd>
              <dt>{t("common.phone")}</dt>
              <dd dir="ltr" className="ltr-value">{c.phone ?? "—"}</dd>
              <dt>{t("common.email")}</dt>
              <dd dir="ltr" className="ltr-value">{c.email ?? "—"}</dd>
            </dl>
            {c.notes && <p className="notes">{c.notes}</p>}
          </Card>

          {c.opportunities && (
            <Card
              title={t("crm.deals")}
              testId="company-deals"
              action={
                can(me, "pipeline.create") && (
                  <button type="button" className="button button-small" onClick={() => setNewDeal(true)}>
                    {t("pipeline.add")}
                  </button>
                )
              }
            >
              {c.opportunities.length === 0 ? (
                <p className="muted">{t("crm.no_deals")}</p>
              ) : (
                <ul className="simple-list">
                  {c.opportunities.map((o) => (
                    <li key={o.id}>
                      <div>
                        <Link to={`/pipeline/${o.id}`} className="cell-primary">
                          {o.title}
                        </Link>
                        <div className="muted small">
                          {formatMoney(o.estimated_value, o.currency, lng)}
                          {o.expected_close && ` · ${formatDate(o.expected_close, lng)}`}
                        </div>
                      </div>
                      <StageBadge stage={o.stage} />
                    </li>
                  ))}
                </ul>
              )}
            </Card>
          )}
        </div>
      </div>

      <Dialog open={editing} title={t("crm.edit_title")} onClose={() => setEditing(false)}>
        {editing && (
          <CompanyForm
            company={c}
            onCancel={() => setEditing(false)}
            onDone={async () => {
              setEditing(false);
              setNotice(t("crm.saved"));
              await refresh();
            }}
          />
        )}
      </Dialog>
      <Dialog open={contact !== null} title={contact === "new" ? t("crm.add_contact") : t("crm.edit_contact")} onClose={() => setContact(null)}>
        {contact !== null && (
          <ContactForm
            companyId={c.id}
            contact={contact === "new" ? null : contact}
            onCancel={() => setContact(null)}
            onDone={async (saved) => {
              setContact(null);
              setNotice(t("crm.contact_saved", { name: saved.full_name }));
              await refresh();
            }}
          />
        )}
      </Dialog>
      <Dialog open={newDeal} title={t("pipeline.create_title")} onClose={() => setNewDeal(false)}>
        {newDeal && (
          <OpportunityForm
            opportunity={null}
            company={{ id: c.id, name: c.name, contacts: c.contacts ?? [] }}
            onCancel={() => setNewDeal(false)}
            onDone={async () => {
              setNewDeal(false);
              await refresh();
            }}
          />
        )}
      </Dialog>
    </div>
  );
}
