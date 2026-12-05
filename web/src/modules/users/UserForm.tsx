import { useState, type FormEvent } from "react";
import { useMutation, useQuery, useQueryClient } from "@tanstack/react-query";
import { useTranslation } from "react-i18next";
import { adminApi, usersApi, type UserInput } from "../../api/endpoints";
import type { Locale, Scope, User } from "../../api/types";
import { useAuth } from "../../auth/AuthProvider";
import { can } from "../../auth/permissions";
import { ErrorMessage, Field, useLang } from "../../components/ui";
import { useDepartments } from "../departments";
import { PermissionGrants } from "../roles/PermissionGrants";

export function UserForm({
  user,
  allUsers,
  onDone,
  onCancel,
}: {
  user: User | null;
  allUsers: User[];
  onDone: (saved: User, created: boolean) => void;
  onCancel: () => void;
}) {
  const { t } = useTranslation();
  const lng = useLang();
  const { me } = useAuth();
  const queryClient = useQueryClient();
  const departments = useDepartments();
  const roles = useQuery({ queryKey: ["roles"], queryFn: adminApi.roles, enabled: can(me, "roles.read") });

  const [fullName, setFullName] = useState(user?.full_name ?? "");
  const [email, setEmail] = useState(user?.email ?? "");
  const [password, setPassword] = useState("");
  const [department, setDepartment] = useState(user?.department ?? "");
  const [managerId, setManagerId] = useState(user?.manager_id ?? "");
  const [locale, setLocale] = useState<Locale>(user?.locale ?? lng);
  const [active, setActive] = useState(user?.is_active ?? true);
  const [selectedRoles, setSelectedRoles] = useState<string[]>(user?.roles ?? []);
  const [username, setUsername] = useState(user?.username ?? "");
  const [jobTitle, setJobTitle] = useState(user?.job_title ?? "");
  const [extra, setExtra] = useState<Record<string, Scope>>(user?.extra_permissions ?? {});
  const [temporary, setTemporary] = useState<string | null>(null);
  const canDeactivate = can(me, "users.delete", "all");
  const canGrant = can(me, "roles.read");

  const reset = useMutation({
    mutationFn: () => usersApi.resetPassword(user!.id),
    onSuccess: (r) => setTemporary(r.temporary_password),
  });

  const save = useMutation({
    mutationFn: (input: UserInput) => (user ? usersApi.update(user.id, input) : usersApi.create(input)),
    onSuccess: async (saved) => {
      await queryClient.invalidateQueries({ queryKey: ["users"] });
      await queryClient.invalidateQueries({ queryKey: ["dashboard"] });
      onDone(saved, user === null);
    },
  });

  function submit(event: FormEvent) {
    event.preventDefault();
    const input: UserInput = {
      full_name: fullName.trim(),
      department: department || null,
      manager_id: managerId || null,
      locale,
      roles: selectedRoles,
      username: username.trim().toLowerCase() || null,
      job_title: jobTitle.trim() || null,
    };
    if (canGrant) input.extra_permissions = extra;
    if (!user) {
      input.email = email.trim();
      input.password = password;
    } else {
      if (canDeactivate && active !== user.is_active) input.is_active = active;
      if (password) input.password = password;
    }
    save.mutate(input);
  }

  const toggleRole = (code: string) =>
    setSelectedRoles((current) => (current.includes(code) ? current.filter((c) => c !== code) : [...current, code]));

  const managers = allUsers.filter((u) => u.is_active && u.id !== user?.id);
  const isSelf = user?.id === me?.id;

  return (
    <form className="form" onSubmit={submit} data-testid="user-form">
      <ErrorMessage error={save.error ?? reset.error} />
      {temporary && (
        <div className="alert alert-warn" role="status" data-testid="temporary-password">
          <div>
            <strong>{t("users.temporary_password")}</strong>{" "}
            <code dir="ltr" className="mono">{temporary}</code>
            <div className="small">{t("users.temporary_password_hint")}</div>
          </div>
        </div>
      )}
      <div className="form-grid">
        <Field label={t("users.name")}>
          {(id) => <input id={id} required value={fullName} onChange={(e) => setFullName(e.target.value)} />}
        </Field>
        <Field label={t("users.email")}>
          {(id) => (
            <input
              id={id}
              type="email"
              dir="ltr"
              required
              disabled={user !== null}
              value={email}
              onChange={(e) => setEmail(e.target.value)}
            />
          )}
        </Field>
        <Field label={t("users.username")} hint={t("users.username_hint")}>
          {(id, hintId) => (
            <input
              id={id}
              dir="ltr"
              autoCapitalize="none"
              spellCheck={false}
              maxLength={40}
              pattern="[a-zA-Z0-9][a-zA-Z0-9._\-]{2,39}"
              aria-describedby={hintId}
              value={username}
              onChange={(e) => setUsername(e.target.value)}
            />
          )}
        </Field>
        <Field label={t("users.job_title")}>
          {(id) => <input id={id} maxLength={100} value={jobTitle} onChange={(e) => setJobTitle(e.target.value)} />}
        </Field>
        <Field label={t("users.department")}>
          {(id) => (
            <select id={id} value={department} onChange={(e) => setDepartment(e.target.value)}>
              <option value="">{t("departments.none")}</option>
              {departments.data?.map((d) => (
                <option key={d.code} value={d.code}>
                  {d.name[lng]}
                </option>
              ))}
            </select>
          )}
        </Field>
        <Field label={t("users.manager")}>
          {(id) => (
            <select id={id} value={managerId} onChange={(e) => setManagerId(e.target.value)}>
              <option value="">{t("users.no_manager")}</option>
              {managers.map((m) => (
                <option key={m.id} value={m.id}>
                  {m.full_name}
                </option>
              ))}
            </select>
          )}
        </Field>
        <Field label={t("users.locale")}>
          {(id) => (
            <select id={id} value={locale} onChange={(e) => setLocale(e.target.value as Locale)}>
              <option value="en">English</option>
              <option value="ar">العربية</option>
            </select>
          )}
        </Field>
        <Field
          label={user ? t("users.reset_password") : t("users.password")}
          hint={user ? t("users.reset_password_hint") : t("users.password_hint")}
        >
          {(id, hintId) => (
            <input
              id={id}
              type="password"
              autoComplete="new-password"
              required={!user}
              minLength={12}
              aria-describedby={hintId}
              value={password}
              onChange={(e) => setPassword(e.target.value)}
            />
          )}
        </Field>
      </div>

      {roles.data && (
        <fieldset className="role-picker">
          <legend>{t("users.roles")}</legend>
          <div className="checkbox-grid">
            {roles.data.map((role) => (
              <label key={role.code} className="checkbox">
                <input
                  type="checkbox"
                  checked={selectedRoles.includes(role.code)}
                  onChange={() => toggleRole(role.code)}
                />
                {t(`roles.${role.code}`, { defaultValue: role.name })}
              </label>
            ))}
          </div>
        </fieldset>
      )}

      {canGrant && (
        <fieldset className="role-picker">
          <legend>{t("users.extra_permissions")}</legend>
          <p className="hint">{t("users.extra_permissions_hint")}</p>
          <PermissionGrants value={extra} onChange={setExtra} />
        </fieldset>
      )}

      {user && !isSelf && can(me, "users.manage", "all") && (
        <div className="action-row">
          <button type="button" className="button button-small" disabled={reset.isPending} onClick={() => reset.mutate()}>
            {t("users.generate_password")}
          </button>
          <span className="hint">{t("users.generate_password_hint")}</span>
        </div>
      )}

      {user && !isSelf && canDeactivate && (
        <label className="checkbox">
          <input type="checkbox" checked={active} onChange={(e) => setActive(e.target.checked)} />
          <span>
            {t("users.active")}
            <small className="hint block">{t("users.active_hint")}</small>
          </span>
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
