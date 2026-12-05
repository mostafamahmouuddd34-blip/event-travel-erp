import { NavLink, Outlet } from "react-router-dom";
import { useTranslation } from "react-i18next";
import { useAuth } from "../auth/AuthProvider";
import { can } from "../auth/permissions";
import { LanguageToggle } from "./LanguageToggle";

interface NavItem {
  to: string;
  label: string;
  icon: string;
  permission?: string;
}

// Navigation shows only what the signed-in user's roles allow.
export function AppShell() {
  const { t } = useTranslation();
  const { me, signOut } = useAuth();

  const items: NavItem[] = [
    { to: "/", label: t("nav.dashboard"), icon: "◧" },
    { to: "/events", label: t("nav.events"), icon: "◈", permission: "events.read" },
    { to: "/leads", label: t("nav.leads"), icon: "◇", permission: "leads.read" },
    { to: "/companies", label: t("nav.companies"), icon: "▣", permission: "crm.read" },
    { to: "/pipeline", label: t("nav.pipeline"), icon: "▤", permission: "pipeline.read" },
    { to: "/quotes", label: t("nav.quotes"), icon: "❏", permission: "packages.read" },
    { to: "/bookings", label: t("nav.bookings"), icon: "✓", permission: "bookings.read" },
    { to: "/hotels", label: t("nav.hotels"), icon: "⌂", permission: "hotels.read" },
    { to: "/pricing", label: t("nav.pricing"), icon: "%", permission: "pricing.read" },
    { to: "/staff", label: t("nav.users"), icon: "◎", permission: "users.read" },
    { to: "/roles", label: t("nav.roles"), icon: "⚿", permission: "roles.read" },
    { to: "/audit", label: t("nav.audit"), icon: "☰", permission: "audit.read" },
    { to: "/account", label: t("nav.account"), icon: "◉" },
  ];

  return (
    <div className="shell">
      <a className="skip-link" href="#main">
        {t("common.skip_to_content")}
      </a>
      <aside className="sidebar">
        <div className="brand">
          <span className="brand-mark" aria-hidden="true">
            ✈
          </span>
          <span className="brand-name">{t("app.name")}</span>
        </div>
        <nav aria-label={t("nav.main")}>
          <ul>
            {items
              .filter((item) => !item.permission || can(me, item.permission))
              .map((item) => (
                <li key={item.to}>
                  <NavLink to={item.to} end={item.to === "/"}>
                    <span className="nav-icon" aria-hidden="true">
                      {item.icon}
                    </span>
                    {item.label}
                  </NavLink>
                </li>
              ))}
          </ul>
        </nav>
      </aside>
      <div className="main-column">
        <header className="topbar">
          <span className="topbar-user" data-testid="current-user">
            {me?.full_name}
          </span>
          <div className="topbar-actions">
            <LanguageToggle />
            <button type="button" className="button button-ghost" onClick={() => void signOut()}>
              {t("common.sign_out")}
            </button>
          </div>
        </header>
        <main id="main" className="content" tabIndex={-1}>
          <Outlet />
        </main>
      </div>
    </div>
  );
}
