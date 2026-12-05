import { useState } from "react";
import { Link, useNavigate } from "react-router-dom";
import { keepPreviousData, useQuery } from "@tanstack/react-query";
import { useTranslation } from "react-i18next";
import { hotelsApi } from "../../api/hotels";
import { useAuth } from "../../auth/AuthProvider";
import { can } from "../../auth/permissions";
import { Badge, Card, DemoBadge, Dialog, ErrorMessage, PageHeader, useLang } from "../../components/ui";
import { formatNumber } from "../../i18n/format";
import { HotelForm } from "./HotelForm";
import { hotelPlace, Stars } from "./shared";

export function HotelsPage() {
  const { t } = useTranslation();
  const lng = useLang();
  const { me } = useAuth();
  const navigate = useNavigate();
  const canCreate = can(me, "hotels.create");
  const [search, setSearch] = useState("");
  const [activeOnly, setActiveOnly] = useState(true);
  const [creating, setCreating] = useState(false);

  const hotels = useQuery({
    queryKey: ["hotels", { search, activeOnly }],
    queryFn: () => hotelsApi.list({ q: search, active: activeOnly ? 1 : undefined }),
    placeholderData: keepPreviousData,
  });

  return (
    <div>
      <PageHeader
        title={t("hotels.title")}
        subtitle={t("hotels.subtitle")}
        action={
          <div className="action-row">
            <Link className="button" to="/inventory">
              {t("inventory.title")}
            </Link>
            {canCreate && (
              <button type="button" className="button button-primary" onClick={() => setCreating(true)}>
                {t("hotels.add")}
              </button>
            )}
          </div>
        }
      />
      <Card>
        <div className="toolbar">
          <input
            type="search"
            placeholder={t("hotels.search_placeholder")}
            aria-label={t("common.search")}
            value={search}
            onChange={(e) => setSearch(e.target.value)}
          />
          <label className="checkbox inline-check">
            <input type="checkbox" checked={activeOnly} onChange={(e) => setActiveOnly(e.target.checked)} />
            {t("hotels.active_only")}
          </label>
          <span className="muted small toolbar-count">{t("hotels.count", { count: hotels.data?.length ?? 0 })}</span>
        </div>
        <ErrorMessage error={hotels.error} />
        {hotels.isPending ? (
          <p role="status">{t("common.loading")}</p>
        ) : (
          <div className="table-wrap">
            <table className="table" data-testid="hotels-table">
              <thead>
                <tr>
                  <th scope="col">{t("hotels.name")}</th>
                  <th scope="col">{t("common.city")}</th>
                  <th scope="col">{t("hotels.contact_name")}</th>
                  <th scope="col">{t("hotels.blocks")}</th>
                  <th scope="col">{t("hotels.upcoming_rooms")}</th>
                </tr>
              </thead>
              <tbody>
                {hotels.data?.map((h) => (
                  <tr key={h.id}>
                    <td>
                      <Link className="cell-primary" to={`/hotels/${h.id}`}>
                        {h.name}
                      </Link>{" "}
                      <Stars count={h.stars} />
                      {!h.active && (
                        <>
                          {" "}
                          <Badge>{t("common.inactive")}</Badge>
                        </>
                      )}
                      {h.is_demo && (
                        <>
                          {" "}
                          <DemoBadge />
                        </>
                      )}
                    </td>
                    <td>{hotelPlace(h, lng)}</td>
                    <td>
                      {h.contact_name ?? "—"}
                      {h.email && (
                        <div className="muted small" dir="ltr">
                          {h.email}
                        </div>
                      )}
                    </td>
                    <td>{formatNumber(h.block_count, lng)}</td>
                    <td>{formatNumber(h.upcoming_rooms, lng)}</td>
                  </tr>
                ))}
              </tbody>
            </table>
            {hotels.data?.length === 0 && <p className="muted empty-row">{t("hotels.empty")}</p>}
          </div>
        )}
      </Card>

      <Dialog open={creating} title={t("hotels.create_title")} onClose={() => setCreating(false)}>
        {creating && (
          <HotelForm
            hotel={null}
            onCancel={() => setCreating(false)}
            onDone={(saved) => {
              setCreating(false);
              navigate(`/hotels/${saved.id}`);
            }}
          />
        )}
      </Dialog>
    </div>
  );
}
