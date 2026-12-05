import { Link } from "react-router-dom";
import { useQuery } from "@tanstack/react-query";
import { useTranslation } from "react-i18next";
import { adminApi } from "../../api/endpoints";
import type { ActivityItem } from "../../api/types";
import { Badge, Card, ErrorMessage, Stat, useLang } from "../../components/ui";
import { countryName, formatDateRange, formatDateTime, formatNumber, formatRelative, formatTotals } from "../../i18n/format";
import { departmentName, useDepartments } from "../departments";
import { DueDate } from "../bookings/shared";

const entityPath = (type: string, id: string) =>
  type === "lead" ? `/leads/${id}` : type === "company" ? `/companies/${id}` : `/pipeline/${id}`;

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

      {(d.tasks || d.leads || d.pipeline) && (
        <div className="grid grid-2">
          {d.tasks && (
            <Card
              title={t("dashboard.my_tasks")}
              testId="card-tasks"
              action={d.tasks.overdue > 0 && <Badge tone="warn">{t("dashboard.overdue", { count: d.tasks.overdue })}</Badge>}
            >
              {d.tasks.next.length === 0 ? (
                <p className="muted">{t("dashboard.no_tasks")}</p>
              ) : (
                <ul className="simple-list">
                  {d.tasks.next.map((task) => (
                    <li key={task.id}>
                      <div>
                        <Link to={entityPath(task.entity_type, task.entity_id)} className="cell-primary">
                          {task.subject}
                        </Link>
                        <div className="muted small">{task.entity_label}</div>
                      </div>
                      <span className={`small nowrap ${task.overdue ? "text-warn" : "muted"}`}>
                        {task.due_at ? formatRelative(task.due_at, lng) : "—"}
                      </span>
                    </li>
                  ))}
                </ul>
              )}
            </Card>
          )}
          {d.pipeline && (
            <Card
              title={t("dashboard.pipeline")}
              testId="card-pipeline"
              action={<Link to="/pipeline">{t("dashboard.open_pipeline")}</Link>}
            >
              <div className="stats">
                <Stat label={t("dashboard.open_deals")} value={formatNumber(d.pipeline.open_count, lng)} />
                <Stat label={t("dashboard.open_value")} value={formatTotals(d.pipeline.open_totals, lng)} />
                <Stat label={t("dashboard.weighted_value")} value={formatTotals(d.pipeline.weighted_totals, lng)} />
                <Stat label={t("dashboard.won_this_month")} value={formatTotals(d.pipeline.won_this_month_totals, lng)} tone="good" />
              </div>
              <p className="muted small">{t("dashboard.scope_note", { scope: t(`scopes.${d.pipeline.scope}`) })} · {t("dashboard.weighted_hint")}</p>
            </Card>
          )}
          {d.leads && (
            <Card title={t("dashboard.leads")} testId="card-leads" action={<Link to="/leads">{t("dashboard.view_all")}</Link>}>
              <div className="stats">
                <Stat label={t("dashboard.open_leads")} value={formatNumber(d.leads.open, lng)} />
                <Stat label={t("dashboard.my_leads")} value={formatNumber(d.leads.mine_open, lng)} />
                {d.leads.scope !== "own" && (
                  <Stat label={t("dashboard.unassigned")} value={formatNumber(d.leads.unassigned, lng)} tone={d.leads.unassigned > 0 ? "warn" : undefined} />
                )}
                <Stat label={t("dashboard.converted")} value={formatNumber(d.leads.by_status.converted ?? 0, lng)} tone="good" />
              </div>
            </Card>
          )}
          {d.upcoming_events && (
            <Card title={t("dashboard.upcoming_events")} testId="card-events" action={<Link to="/events">{t("dashboard.view_all")}</Link>}>
              {d.upcoming_events.length === 0 ? (
                <p className="muted">{t("dashboard.no_events")}</p>
              ) : (
                <ul className="simple-list">
                  {d.upcoming_events.map((ev) => (
                    <li key={ev.id}>
                      <div>
                        <div className="cell-primary">{ev.name}</div>
                        <div className="muted small">
                          <bdi>{ev.city}</bdi>{lng === "ar" ? "، " : ", "}<bdi>{countryName(ev.country, lng)}</bdi> · <bdi>{formatDateRange(ev.start_date, ev.end_date, lng)}</bdi>
                        </div>
                      </div>
                      <span className="muted small nowrap">{t("dashboard.event_leads", { count: ev.lead_count })}</span>
                    </li>
                  ))}
                </ul>
              )}
            </Card>
          )}
        </div>
      )}

      {d.bookings && (
        <Card title={t("dashboard.bookings")} action={<Link to="/bookings">{t("dashboard.view_all")}</Link>} testId="card-bookings">
          <div className="stats">
            {d.bookings.awaiting_booking > 0 && (
              <Stat label={t("dashboard.awaiting_booking")} value={formatNumber(d.bookings.awaiting_booking, lng)} tone="warn" />
            )}
            <Stat label={t("dashboard.bookings_pending")} value={formatNumber(d.bookings.pending, lng)} tone={d.bookings.pending > 0 ? "warn" : undefined} />
            <Stat label={t("dashboard.bookings_open")} value={formatNumber(d.bookings.processing, lng)} />
            <Stat label={t("dashboard.bookings_confirmed")} value={formatNumber(d.bookings.confirmed, lng)} tone="good" />
            <Stat label={t("dashboard.rooms_unconfirmed")} value={formatNumber(d.bookings.rooms_unconfirmed, lng)} tone={d.bookings.rooms_unconfirmed > 0 ? "warn" : undefined} />
            <Stat label={t("dashboard.rooms_unnamed")} value={formatNumber(d.bookings.rooms_unnamed, lng)} tone={d.bookings.rooms_unnamed > 0 ? "warn" : undefined} />
          </div>
          <h3>{t("dashboard.rooming_due")}</h3>
          {d.bookings.rooming_due.length === 0 ? (
            <p className="muted">{t("dashboard.no_rooming_due")}</p>
          ) : (
            <ul className="simple-list">
              {d.bookings.rooming_due.map((b) => (
                <li key={b.id}>
                  <div>
                    <Link className="cell-primary" to={`/bookings/${b.id}`}>
                      {b.label} · {b.company}
                    </Link>
                    <div className="muted small">
                      {b.event && <><bdi>{b.event}</bdi> · </>}
                      {t("bookings.of_rooms", { done: b.rooms_named, total: b.rooms_total })}
                    </div>
                  </div>
                  <DueDate date={b.rooming_due} lng={lng} />
                </li>
              ))}
            </ul>
          )}
        </Card>
      )}

      {(d.quotes || d.inventory) && (
        <div className="grid grid-2">
          {d.quotes && (
            <Card
              title={t("dashboard.quotes")}
              action={<span className="muted small">{t("dashboard.scope_note", { scope: t(`scopes.${d.quotes.scope}`) })}</span>}
              testId="card-quotes"
            >
              <div className="stats">
                <Stat label={t("dashboard.quotes_open")} value={formatNumber(d.quotes.draft + d.quotes.pending + d.quotes.approved, lng)} />
                <Stat label={t("dashboard.quotes_sent")} value={formatNumber(d.quotes.sent, lng)} />
                <Stat label={t("dashboard.quotes_accepted")} value={formatNumber(d.quotes.accepted_this_month, lng)} tone="good" />
                <Stat label={t("dashboard.quotes_waiting")} value={formatNumber(d.quotes.waiting_for_me, lng)} tone={d.quotes.waiting_for_me > 0 ? "warn" : undefined} />
              </div>
              {d.quotes.waiting_for_me > 0 && (
                <p>
                  <Link to="/quotes">{t("dashboard.review_quotes", { count: d.quotes.waiting_for_me })}</Link>
                </p>
              )}
            </Card>
          )}
          {d.inventory && (
            <Card title={t("dashboard.inventory")} action={<Link to="/inventory">{t("dashboard.view_all")}</Link>} testId="card-inventory">
              <div className="stats">
                <Stat label={t("inventory.contracted")} value={formatNumber(d.inventory.rooms, lng)} />
                <Stat label={t("inventory.sold")} value={formatNumber(d.inventory.sold, lng)} tone="good" />
                <Stat label={t("inventory.at_risk")} value={formatNumber(d.inventory.at_risk, lng)} tone={d.inventory.at_risk > 0 ? "warn" : undefined} />
                {d.inventory.exposure_totals && (
                  <Stat wide label={t("inventory.exposure")} value={formatTotals(d.inventory.exposure_totals, lng)} tone={Object.keys(d.inventory.exposure_totals).length ? "warn" : undefined} />
                )}
              </div>
              <h3>{t("dashboard.releasing_soon")}</h3>
              {d.inventory.releasing_soon.length === 0 ? (
                <p className="muted">{t("dashboard.no_releases")}</p>
              ) : (
                <ul className="simple-list">
                  {d.inventory.releasing_soon.map((b) => (
                    <li key={b.id}>
                      <div>
                        <Link className="cell-primary" to={`/hotels/${b.hotel.id}`}>{b.hotel.name}</Link>
                        <div className="muted small">
                          <bdi>{b.event.name}</bdi> · {b.room_type} · {t("hotels.pickup_text", { sold: b.sold, rooms: b.rooms, held: b.held })}
                        </div>
                      </div>
                      <Badge tone={b.at_risk > 0 ? "warn" : "neutral"}>{t("hotels.release_in", { count: b.days_to_release ?? 0 })}</Badge>
                    </li>
                  ))}
                </ul>
              )}
            </Card>
          )}
        </div>
      )}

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
