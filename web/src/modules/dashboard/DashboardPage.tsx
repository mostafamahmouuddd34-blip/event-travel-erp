import { Link } from "react-router-dom";
import { useQuery } from "@tanstack/react-query";
import { useTranslation } from "react-i18next";
import { adminApi } from "../../api/endpoints";
import type { ActivityItem } from "../../api/types";
import { Badge, Card, ErrorMessage, Stat, useLang } from "../../components/ui";
import { formatDateTime, formatNumber, formatRelative } from "../../i18n/format";
import { departmentName, useDepartments } from "../departments";

// The dashboard is assembled from what the server returns for this user: sections appear
// only when the user's roles include the permission behind them, at the user's scope.
export function DashboardPage() {
  const { t } = useTranslation();
  const lng = useLang();
  const dashboard = useQuery({ queryKey: ["dashboard"], queryFn: adminApi.dashboard, refetchInterval: 60_000 });
  const departments = useDepartments();

  if (dashboard.isPending) return <p role="status">{t("common.loading")}</p>;
  if (dashboard.error) return <ErrorMessage error={dashboard.error} />;
  const d = dashboard.data;
  const deptName = (code: string | null) => departmentName(departments.data, code, lng, t("departments.none"));
  const maxDept = Math.max(1, ...(d.people?.by_department.map((x) => x.count) ?? [1]));

  return (
    <div className="dashboard">
      <div className="page-header">
        <div>
          <h1>{t("dashboard.welcome", { name: d.me.full_name })}</h1>
          <p className="muted">
            {deptName(d.me.department)} · {t("dashboard.last_login")}: {formatDateTime(d.me.last_login_at, lng)} ·{" "}
            {t("dashboard.session_ends")}: {formatDateTime(d.me.session_expires_at, lng)}
          </p>
        </div>
      </div>

      <div className="grid grid-2">
        <Card title={t("dashboard.your_roles")} testId="card-roles">
          {d.me.roles.length === 0 ? (
            <p className="muted">{t("dashboard.no_roles")}</p>
          ) : (
            <ul className="chip-list">
              {d.me.roles.map((role) => (
                <li key={role}>
                  <Badge>{t(`roles.${role}`, { defaultValue: role })}</Badge>
                </li>
              ))}
            </ul>
          )}
        </Card>
        <Card title={t("dashboard.your_access")} testId="card-access">
          <p className="muted small">{t("dashboard.access_hint")}</p>
          <ul className="access-list">
            {Object.entries(d.access)
              .sort(([a], [b]) => a.localeCompare(b))
              .map(([module, scope]) => (
                <li key={module}>
                  <span>{t(`modules.${module}`, { defaultValue: module })}</span>
                  <Badge tone="scope">{t(`scopes.${scope}`)}</Badge>
                </li>
              ))}
          </ul>
        </Card>
      </div>

      {d.people && (
        <Card
          title={t("dashboard.people")}
          action={<span className="muted small">{t("dashboard.scope_note", { scope: t(`scopes.${d.people.scope}`) })}</span>}
          testId="card-people"
        >
          <div className="stats">
            <Stat label={t("dashboard.total")} value={formatNumber(d.people.total, lng)} />
            <Stat label={t("dashboard.active")} value={formatNumber(d.people.active, lng)} tone="good" />
            <Stat label={t("dashboard.signed_in_7d")} value={formatNumber(d.people.signed_in_7d, lng)} />
            <Stat
              label={t("dashboard.locked")}
              value={formatNumber(d.people.locked, lng)}
              tone={d.people.locked > 0 ? "warn" : undefined}
            />
          </div>
          <div className="grid grid-2">
            <div>
              <h3>{t("dashboard.by_department")}</h3>
              <ul className="bar-list">
                {d.people.by_department.map((row) => (
                  <li key={row.department}>
                    <span className="bar-label">{deptName(row.department)}</span>
                    <span className="bar-track">
                      <span className="bar-fill" style={{ inlineSize: `${(row.count / maxDept) * 100}%` }} />
                    </span>
                    <span className="bar-value">{formatNumber(row.count, lng)}</span>
                  </li>
                ))}
              </ul>
            </div>
            <div>
              <h3>{t("dashboard.recently_active")}</h3>
              <ul className="simple-list">
                {d.people.recently_active.map((p) => (
                  <li key={p.id}>
                    <span>{p.full_name}</span>
                    <span className="muted small">{p.last_login_at ? formatRelative(p.last_login_at, lng) : t("common.never")}</span>
                  </li>
                ))}
              </ul>
            </div>
          </div>
        </Card>
      )}

      <div className="grid grid-2">
        {d.security && (
          <Card
            title={t("dashboard.security")}
            action={<span className="muted small">{t("dashboard.scope_note", { scope: t(`scopes.${d.security.scope}`) })}</span>}
            testId="card-security"
          >
            <div className="stats">
              <Stat label={t("dashboard.logins")} value={formatNumber(d.security.logins_24h, lng)} />
              <Stat
                label={t("dashboard.failed_logins")}
                value={formatNumber(d.security.failed_logins_24h, lng)}
                tone={d.security.failed_logins_24h > 0 ? "warn" : undefined}
              />
              <Stat label={t("dashboard.changes")} value={formatNumber(d.security.changes_24h, lng)} />
            </div>
          </Card>
        )}
        {d.roles && (
          <Card title={t("dashboard.roles_title")} action={<Link to="/roles">{t("dashboard.view_all")}</Link>} testId="card-role-usage">
            <ul className="simple-list">
              {d.roles
                .filter((r) => r.active_users > 0)
                .map((r) => (
                  <li key={r.code}>
                    <span>{t(`roles.${r.code}`, { defaultValue: r.code })}</span>
                    <span className="muted small">{t("dashboard.active_users", { count: r.active_users })}</span>
                  </li>
                ))}
            </ul>
          </Card>
        )}
      </div>

      <div className="grid grid-2">
        {d.recent_activity && (
          <Card title={t("dashboard.recent_activity")} action={<Link to="/audit">{t("dashboard.view_all")}</Link>} testId="card-recent-activity">
            <ActivityList items={d.recent_activity} showActor />
          </Card>
        )}
        <Card title={t("dashboard.my_activity")} testId="card-my-activity">
          <ActivityList items={d.my_activity} />
        </Card>
      </div>
    </div>
  );
}

function ActivityList({ items, showActor = false }: { items: ActivityItem[]; showActor?: boolean }) {
  const { t } = useTranslation();
  const lng = useLang();
  if (items.length === 0) return <p className="muted">{t("dashboard.no_activity")}</p>;
  return (
    <ul className="activity-list">
      {items.map((item) => (
        <li key={item.id}>
          <span className={`dot ${item.action === "auth.login_failed" ? "dot-warn" : ""}`} aria-hidden="true" />
          <span className="activity-text">
            {showActor && <strong>{item.actor_name ?? t("common.system")} · </strong>}
            {t(`actions.${item.action}`, { defaultValue: item.action })}
          </span>
          <time className="muted small" dateTime={item.occurred_at} title={formatDateTime(item.occurred_at, lng)}>
            {formatRelative(item.occurred_at, lng)}
          </time>
        </li>
      ))}
    </ul>
  );
}
