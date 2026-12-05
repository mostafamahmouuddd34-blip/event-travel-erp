import { useMemo, useState, type FormEvent } from "react";
import { useMutation, useQuery, useQueryClient } from "@tanstack/react-query";
import { useTranslation } from "react-i18next";
import { adminApi, rolesApi } from "../../api/endpoints";
import type { Role, Scope } from "../../api/types";
import { useAuth } from "../../auth/AuthProvider";
import { can } from "../../auth/permissions";
import { Badge, Card, Dialog, ErrorMessage, Field, Notice, PageHeader } from "../../components/ui";
import { PermissionMatrix, SCOPES } from "./PermissionGrants";

// Roles are editable: administrators add a role for a new job, change what a role allows, and
// remove custom roles nobody holds. The overview shows every role side by side.
export function RolesPage() {
  const { t } = useTranslation();
  const { me } = useAuth();
  const queryClient = useQueryClient();
  const roles = useQuery({ queryKey: ["roles"], queryFn: adminApi.roles });
  const canManage = can(me, "roles.manage", "all");
  const [editing, setEditing] = useState<Role | "new" | null>(null);
  const [notice, setNotice] = useState<string | null>(null);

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

  const roleName = (r: Role) => t(`roles.${r.code}`, { defaultValue: r.name });
  const done = async (message: string) => {
    setEditing(null);
    setNotice(message);
    await queryClient.invalidateQueries({ queryKey: ["roles"] });
    await queryClient.invalidateQueries({ queryKey: ["me"] });
  };

  return (
    <div>
      <PageHeader
        title={t("rolesPage.title")}
        subtitle={t("rolesPage.subtitle")}
        action={
          canManage && (
            <button type="button" className="button button-primary" onClick={() => setEditing("new")}>
              {t("rolesPage.add")}
            </button>
          )
        }
      />
      {notice && <Notice>{notice}</Notice>}

      <Card title={t("rolesPage.list")} testId="roles-list">
        {roles.error && <ErrorMessage error={roles.error} />}
        <div className="table-wrap">
          <table className="table">
            <thead>
              <tr>
                <th scope="col">{t("rolesPage.role")}</th>
                <th scope="col">{t("rolesPage.people")}</th>
                <th scope="col">{t("rolesPage.permission_count")}</th>
                {canManage && <th scope="col"><span className="visually-hidden">{t("common.actions")}</span></th>}
              </tr>
            </thead>
            <tbody>
              {roles.data?.map((r) => (
                <tr key={r.code}>
                  <td>
                    <div className="cell-primary">
                      {roleName(r)} {!r.is_system && <Badge tone="scope">{t("rolesPage.custom")}</Badge>}
                    </div>
                    {r.description && <div className="muted small">{r.description}</div>}
                  </td>
                  <td>{r.user_count ?? "—"}</td>
                  <td>{Object.keys(r.permissions).length}</td>
                  {canManage && (
                    <td className="cell-actions">
                      {r.code !== "owner" && (
                        <button type="button" className="button button-small" onClick={() => setEditing(r)} aria-label={`${t("common.edit")} ${roleName(r)}`}>
                          {t("common.edit")}
                        </button>
                      )}
                    </td>
                  )}
                </tr>
              ))}
            </tbody>
          </table>
        </div>
      </Card>

      <Card title={t("rolesPage.overview")}>
        <div className="legend" aria-label={t("rolesPage.legend")}>
          {SCOPES.map((s) => (
            <span key={s} className={`scope-pill scope-${s}`}>
              {t(`scopes.${s}`)}
            </span>
          ))}
        </div>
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
                      {roleName(r)}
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

      <Dialog
        open={editing !== null}
        wide
        title={editing === "new" ? t("rolesPage.add") : t("rolesPage.edit_title", { name: editing ? roleName(editing) : "" })}
        onClose={() => setEditing(null)}
      >
        {editing !== null && (
          <RoleForm
            role={editing === "new" ? null : editing}
            onCancel={() => setEditing(null)}
            onDone={(message) => done(message)}
          />
        )}
      </Dialog>
    </div>
  );
}

function RoleForm({ role, onDone, onCancel }: { role: Role | null; onDone: (message: string) => void; onCancel: () => void }) {
  const { t } = useTranslation();
  const [name, setName] = useState(role ? t(`roles.${role.code}`, { defaultValue: role.name }) : "");
  const [description, setDescription] = useState(role?.description ?? "");
  const [grants, setGrants] = useState<Record<string, Scope>>(role?.permissions ?? {});
  const [confirmDelete, setConfirmDelete] = useState(false);

  const save = useMutation({
    mutationFn: () => {
      const input = { name: name.trim(), description: description.trim(), permissions: grants };
      return role ? rolesApi.update(role.code, input) : rolesApi.create(input);
    },
    onSuccess: (saved) => onDone(t(role ? "rolesPage.saved" : "rolesPage.created", { name: saved.name })),
  });
  const remove = useMutation({
    mutationFn: () => rolesApi.remove(role!.code),
    onSuccess: () => onDone(t("rolesPage.deleted", { name: role!.name })),
  });

  function submit(e: FormEvent) {
    e.preventDefault();
    save.mutate();
  }

  return (
    <form className="form" onSubmit={submit} data-testid="role-form">
      <ErrorMessage error={save.error ?? remove.error} />
      {role?.is_system && <p className="hint">{t("rolesPage.system_hint")}</p>}
      <div className="form-grid">
        <Field label={t("rolesPage.name")}>
          {(id) => <input id={id} required maxLength={100} value={name} onChange={(e) => setName(e.target.value)} />}
        </Field>
        <Field label={t("rolesPage.description")}>
          {(id) => <input id={id} maxLength={300} value={description} onChange={(e) => setDescription(e.target.value)} />}
        </Field>
      </div>
      <p className="hint">{t("rolesPage.matrix_hint")}</p>
      <PermissionMatrix value={grants} onChange={setGrants} />
      <div className="form-actions">
        {role && !role.is_system && (
          confirmDelete ? (
            <span className="action-row me-auto">
              <span className="small">{t("rolesPage.delete_confirm")}</span>
              <button type="button" className="button button-small button-danger" disabled={remove.isPending} onClick={() => remove.mutate()}>
                {t("rolesPage.delete_yes")}
              </button>
              <button type="button" className="button button-small" onClick={() => setConfirmDelete(false)}>
                {t("common.cancel")}
              </button>
            </span>
          ) : (
            <button type="button" className="button button-ghost me-auto" onClick={() => setConfirmDelete(true)}>
              {t("rolesPage.delete")}
            </button>
          )
        )}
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
