import { useMemo, useState } from "react";
import { useQuery } from "@tanstack/react-query";
import { useTranslation } from "react-i18next";
import { usersApi } from "../../api/endpoints";
import type { User } from "../../api/types";
import { useAuth } from "../../auth/AuthProvider";
import { can } from "../../auth/permissions";
import { Badge, Card, Dialog, ErrorMessage, Notice, PageHeader, useLang } from "../../components/ui";
import { formatRelative } from "../../i18n/format";
import { departmentName, useDepartments } from "../departments";
import { UserForm } from "./UserForm";

type StatusFilter = "all" | "active" | "inactive";

export function UsersPage() {
  const { t } = useTranslation();
  const lng = useLang();
  const { me } = useAuth();
  const users = useQuery({ queryKey: ["users"], queryFn: usersApi.list });
  const departments = useDepartments();
  // The server checks these again; here they only decide which buttons show.
  const canCreate = can(me, "users.create", "all");
  const canManage = can(me, "users.manage", "all") || can(me, "users.delete", "all");

  const [search, setSearch] = useState("");
  const [department, setDepartment] = useState("");
  const [status, setStatus] = useState<StatusFilter>("active");
  const [role, setRole] = useState("");
  const [editing, setEditing] = useState<User | "new" | null>(null);
  const [notice, setNotice] = useState<string | null>(null);

  const filtered = useMemo(() => {
    const q = search.trim().toLowerCase();
    return (users.data ?? []).filter(
      (u) =>
        (!q || u.full_name.toLowerCase().includes(q) || u.email.includes(q) || (u.username ?? "").includes(q) ||
          (u.job_title ?? "").toLowerCase().includes(q)) &&
        (!department || (u.department ?? "none") === department) &&
        (!role || u.roles.includes(role)) &&
        (status === "all" || (status === "active") === u.is_active),
    );
  }, [users.data, search, department, status, role]);
  const roleCodes = useMemo(() => [...new Set((users.data ?? []).flatMap((u) => u.roles))].sort(), [users.data]);

  const deptName = (code: string | null) => departmentName(departments.data, code, lng, t("departments.none"));

  return (
    <div>
      <PageHeader
        title={t("users.title")}
        subtitle={t("users.subtitle")}
        action={
          canCreate && (
            <button type="button" className="button button-primary" onClick={() => setEditing("new")}>
              {t("users.add")}
            </button>
          )
        }
      />
      {notice && <Notice>{notice}</Notice>}
      {!canManage && <p className="muted small">{t("users.view_only")}</p>}

      <Card>
        <div className="toolbar">
          <input
            type="search"
            placeholder={t("users.search_placeholder")}
            aria-label={t("common.search")}
            value={search}
            onChange={(e) => setSearch(e.target.value)}
          />
          <select aria-label={t("users.filter_department")} value={department} onChange={(e) => setDepartment(e.target.value)}>
            <option value="">{t("users.filter_department")}: {t("common.all")}</option>
            {departments.data?.map((d) => (
              <option key={d.code} value={d.code}>
                {d.name[lng]}
              </option>
            ))}
            <option value="none">{t("departments.none")}</option>
          </select>
          <select aria-label={t("users.filter_role")} value={role} onChange={(e) => setRole(e.target.value)}>
            <option value="">{t("users.filter_role")}: {t("common.all")}</option>
            {roleCodes.map((r) => (
              <option key={r} value={r}>
                {t(`roles.${r}`, { defaultValue: r })}
              </option>
            ))}
          </select>
          <select aria-label={t("users.filter_status")} value={status} onChange={(e) => setStatus(e.target.value as StatusFilter)}>
            <option value="active">{t("common.active")}</option>
            <option value="inactive">{t("common.inactive")}</option>
            <option value="all">{t("common.all")}</option>
          </select>
          <span className="muted small toolbar-count">{t("users.count", { count: filtered.length })}</span>
        </div>

        {users.error && <ErrorMessage error={users.error} />}
        {users.isPending ? (
          <p role="status">{t("common.loading")}</p>
        ) : (
          <div className="table-wrap">
            <table className="table" data-testid="users-table">
              <thead>
                <tr>
                  <th scope="col">{t("users.name")}</th>
                  <th scope="col">{t("users.department")}</th>
                  <th scope="col">{t("users.roles")}</th>
                  <th scope="col">{t("common.status")}</th>
                  <th scope="col">{t("users.last_login")}</th>
                  {canManage && <th scope="col"><span className="visually-hidden">{t("common.edit")}</span></th>}
                </tr>
              </thead>
              <tbody>
                {filtered.map((u) => (
                  <tr key={u.id}>
                    <td>
                      <div className="cell-primary">
                        {u.full_name} {u.id === me?.id && <Badge>{t("users.you")}</Badge>}
                      </div>
                      <div className="muted small" dir="ltr">
                        {u.email}
                        {u.username && <> · @{u.username}</>}
                      </div>
                    </td>
                    <td>
                      {deptName(u.department)}
                      {u.job_title && <div className="muted small">{u.job_title}</div>}
                    </td>
                    <td>
                      <ul className="chip-list">
                        {u.roles.map((r) => (
                          <li key={r}>
                            <Badge>{t(`roles.${r}`, { defaultValue: r.replace(/_/g, " ") })}</Badge>
                          </li>
                        ))}
                        {Object.keys(u.extra_permissions ?? {}).length > 0 && (
                          <li>
                            <Badge tone="scope">+{Object.keys(u.extra_permissions).length} {t("users.extra_permissions")}</Badge>
                          </li>
                        )}
                      </ul>
                    </td>
                    <td>
                      <Badge tone={u.is_active ? "good" : "warn"}>{u.is_active ? t("common.active") : t("common.inactive")}</Badge>
                    </td>
                    <td className="muted">{u.last_login_at ? formatRelative(u.last_login_at, lng) : t("common.never")}</td>
                    {canManage && (
                      <td className="cell-actions">
                        <button
                          type="button"
                          className="button button-small"
                          onClick={() => setEditing(u)}
                          aria-label={`${t("common.edit")} ${u.full_name}`}
                        >
                          {t("common.edit")}
                        </button>
                      </td>
                    )}
                  </tr>
                ))}
              </tbody>
            </table>
            {filtered.length === 0 && <p className="muted empty-row">{t("users.empty")}</p>}
          </div>
        )}
      </Card>

      <Dialog
        open={editing !== null}
        title={editing === "new" ? t("users.create_title") : t("users.edit_title", { name: (editing as User | null)?.full_name ?? "" })}
        onClose={() => setEditing(null)}
      >
        {editing !== null && (
          <UserForm
            user={editing === "new" ? null : editing}
            allUsers={users.data ?? []}
            onDone={(saved, created) => {
              setEditing(null);
              setNotice(t(created ? "users.created" : "users.updated", { name: saved.full_name }));
            }}
            onCancel={() => setEditing(null)}
          />
        )}
      </Dialog>
    </div>
  );
}
