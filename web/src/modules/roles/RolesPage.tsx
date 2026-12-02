import { useMemo } from "react";
import { useQuery } from "@tanstack/react-query";
import { useTranslation } from "react-i18next";
import { adminApi } from "../../api/endpoints";
import type { Scope } from "../../api/types";
import { Card, ErrorMessage, PageHeader } from "../../components/ui";

const scopes: Scope[] = ["own", "team", "department", "all"];

// Read-only matrix: permissions (grouped by module) down the side, roles across the top.
export function RolesPage() {
  const { t } = useTranslation();
  const roles = useQuery({ queryKey: ["roles"], queryFn: adminApi.roles });

  const groups = useMemo(() => {
    const keys = new Set<string>();
    roles.data?.forEach((r) => Object.keys(r.permissions).forEach((k) => keys.add(k)));
    const byModule = new Map<string, string[]>();
    [...keys].sort().forEach((key) => {
      const module = key.split(".")[0];
      byModule.set(module, [...(byModule.get(module) ?? []), key]);
    });
    return [...byModule.entries()];
  }, [roles.data]);

  return (
    <div>
      <PageHeader title={t("rolesPage.title")} subtitle={t("rolesPage.subtitle")} />
      <Card>
        <div className="legend" aria-label={t("rolesPage.legend")}>
          {scopes.map((s) => (
            <span key={s} className={`scope-pill scope-${s}`}>
              {t(`scopes.${s}`)}
            </span>
          ))}
        </div>
        {roles.error && <ErrorMessage error={roles.error} />}
        {roles.isPending ? (
          <p role="status">{t("common.loading")}</p>
        ) : (
          <div className="table-wrap">
            <table className="table matrix" data-testid="roles-matrix">
              <thead>
                <tr>
                  <th scope="col">{t("rolesPage.permission")}</th>
                  {roles.data?.map((r) => (
                    <th scope="col" key={r.code} className="matrix-role">
                      {t(`roles.${r.code}`, { defaultValue: r.name })}
                    </th>
                  ))}
                </tr>
              </thead>
              <tbody>
                {groups.map(([module, keys]) => (
                  <ModuleRows key={module} module={module} keys={keys} roles={roles.data ?? []} />
                ))}
              </tbody>
            </table>
          </div>
        )}
      </Card>
    </div>
  );
}

function ModuleRows({
  module,
  keys,
  roles,
}: {
  module: string;
  keys: string[];
  roles: { code: string; permissions: Record<string, Scope> }[];
}) {
  const { t } = useTranslation();
  return (
    <>
      <tr className="matrix-group">
        <th scope="rowgroup" colSpan={roles.length + 1}>
          {t(`modules.${module}`, { defaultValue: module })}
        </th>
      </tr>
      {keys.map((key) => (
        <tr key={key}>
          <th scope="row" className="matrix-perm">
            {t(`perms.${key}`, { defaultValue: key })}
            <div className="muted small" dir="ltr">
              {key}
            </div>
          </th>
          {roles.map((r) => {
            const scope = r.permissions[key];
            return (
              <td key={r.code} className="matrix-cell">
                {scope ? (
                  <span className={`scope-pill scope-${scope}`}>{t(`scopes.${scope}`)}</span>
                ) : (
                  <span className="muted" aria-label={t("rolesPage.no_access")}>
                    –
                  </span>
                )}
              </td>
            );
          })}
        </tr>
      ))}
    </>
  );
}
