// Editors for permissions with a reach: a matrix of modules by action for whole roles, and a
// short list for the extra access one employee gets on top of their roles. What the server
// stores is the same in both: a map from permission key to reach.
import { useMemo, useState } from "react";
import { useQuery } from "@tanstack/react-query";
import { useTranslation } from "react-i18next";
import { rolesApi } from "../../api/endpoints";
import { PERMISSION_ACTIONS, type Permission, type Scope } from "../../api/types";

export const SCOPES: Scope[] = ["own", "team", "department", "all"];

export function usePermissions(enabled = true) {
  return useQuery({ queryKey: ["permissions"], queryFn: rolesApi.permissions, enabled, staleTime: 10 * 60_000 });
}

export function usePermissionLabel() {
  const { t } = useTranslation();
  return (p: Pick<Permission, "key" | "description">) => t(`perms.${p.key}`, { defaultValue: p.description });
}

type Grants = Record<string, Scope>;

function ScopeSelect({ value, onChange, label }: { value: Scope | ""; onChange: (v: Scope | "") => void; label: string }) {
  const { t } = useTranslation();
  return (
    <select className={`scope-select ${value ? `scope-${value}` : ""}`} aria-label={label} value={value} onChange={(e) => onChange(e.target.value as Scope | "")}>
      <option value="">{t("rolesPage.no_access_short")}</option>
      {SCOPES.map((s) => (
        <option key={s} value={s}>
          {t(`scopes.${s}`)}
        </option>
      ))}
    </select>
  );
}

function setGrant(grants: Grants, key: string, scope: Scope | ""): Grants {
  const next = { ...grants };
  if (scope) next[key] = scope;
  else delete next[key];
  return next;
}

// Modules down the side, View / Create / Edit / Delete / Approve / Assign across the top. A cell
// holds a reach picker for each permission of that kind; most cells hold one, some none.
export function PermissionMatrix({ value, onChange, disabled }: { value: Grants; onChange: (next: Grants) => void; disabled?: boolean }) {
  const { t } = useTranslation();
  const permissions = usePermissions();
  const label = usePermissionLabel();
  const modules = useMemo(() => {
    const byModule = new Map<string, Permission[]>();
    for (const p of permissions.data ?? []) byModule.set(p.module, [...(byModule.get(p.module) ?? []), p]);
    return [...byModule.entries()];
  }, [permissions.data]);

  if (permissions.isPending) return <p role="status">{t("common.loading")}</p>;
  return (
    <div className="table-wrap">
      <table className="table matrix permission-matrix" data-testid="permission-matrix">
        <thead>
          <tr>
            <th scope="col">{t("rolesPage.module")}</th>
            {PERMISSION_ACTIONS.map((a) => (
              <th scope="col" key={a}>
                {t(`rolesPage.actions.${a}`)}
              </th>
            ))}
          </tr>
        </thead>
        <tbody>
          {modules.map(([module, perms]) => (
            <tr key={module}>
              <th scope="row">{t(`modules.${module}`, { defaultValue: module })}</th>
              {PERMISSION_ACTIONS.map((action) => {
                const cell = perms.filter((p) => p.action === action);
                return (
                  <td key={action} className="matrix-cell">
                    {cell.length === 0 ? (
                      <span className="muted" aria-hidden="true">·</span>
                    ) : (
                      <div className="stack-tight">
                        {cell.map((p) => (
                          <div key={p.key} title={label(p)}>
                            {cell.length > 1 && <div className="muted small">{label(p)}</div>}
                            {disabled ? (
                              <span className={value[p.key] ? `scope-pill scope-${value[p.key]}` : "muted"}>
                                {value[p.key] ? t(`scopes.${value[p.key]}`) : "–"}
                              </span>
                            ) : (
                              <ScopeSelect
                                label={`${t(`modules.${module}`, { defaultValue: module })}: ${label(p)}`}
                                value={value[p.key] ?? ""}
                                onChange={(s) => onChange(setGrant(value, p.key, s))}
                              />
                            )}
                          </div>
                        ))}
                      </div>
                    )}
                  </td>
                );
              })}
            </tr>
          ))}
        </tbody>
      </table>
    </div>
  );
}

// The extra permissions of one employee: each with its reach, and a row to add another.
export function PermissionGrants({ value, onChange }: { value: Grants; onChange: (next: Grants) => void }) {
  const { t } = useTranslation();
  const permissions = usePermissions();
  const label = usePermissionLabel();
  const [adding, setAdding] = useState("");
  const [scope, setScope] = useState<Scope>("own");
  const byKey = new Map((permissions.data ?? []).map((p) => [p.key, p]));
  const granted = Object.keys(value).sort();
  const available = (permissions.data ?? []).filter((p) => !(p.key in value));

  return (
    <div className="stack" data-testid="extra-permissions">
      {granted.length === 0 ? (
        <p className="muted small">{t("users.no_extra_permissions")}</p>
      ) : (
        <ul className="grant-list">
          {granted.map((key) => {
            const p = byKey.get(key);
            const name = p ? `${t(`modules.${p.module}`, { defaultValue: p.module })}: ${label(p)}` : key;
            return (
              <li key={key}>
                <span>{name}</span>
                <ScopeSelect label={name} value={value[key]} onChange={(s) => onChange(setGrant(value, key, s))} />
                <button type="button" className="link-button" onClick={() => onChange(setGrant(value, key, ""))} aria-label={t("users.remove_permission", { name })}>
                  {t("bookings.remove")}
                </button>
              </li>
            );
          })}
        </ul>
      )}
      <div className="action-row">
        <select aria-label={t("users.add_permission")} value={adding} onChange={(e) => setAdding(e.target.value)}>
          <option value="">{t("users.add_permission")}</option>
          {available.map((p) => (
            <option key={p.key} value={p.key}>
              {t(`modules.${p.module}`, { defaultValue: p.module })}: {label(p)}
            </option>
          ))}
        </select>
        <select aria-label={t("rolesPage.reach")} value={scope} onChange={(e) => setScope(e.target.value as Scope)}>
          {SCOPES.map((s) => (
            <option key={s} value={s}>
              {t(`scopes.${s}`)}
            </option>
          ))}
        </select>
        <button
          type="button"
          className="button button-small"
          disabled={!adding}
          onClick={() => {
            onChange(setGrant(value, adding, scope));
            setAdding("");
          }}
        >
          {t("users.add_grant")}
        </button>
      </div>
    </div>
  );
}
