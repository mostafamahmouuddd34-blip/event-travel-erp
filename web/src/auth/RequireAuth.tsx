import type { ReactNode } from "react";
import { Navigate, useLocation } from "react-router-dom";
import { useTranslation } from "react-i18next";
import { useAuth } from "./AuthProvider";
import { can } from "./permissions";
import type { Scope } from "../api/types";

// Gate for signed-in pages; optionally also for a permission.
export function RequireAuth({
  children,
  permission,
  scope = "own",
}: {
  children: ReactNode;
  permission?: string;
  scope?: Scope;
}) {
  const { me, loading } = useAuth();
  const location = useLocation();
  const { t } = useTranslation();

  if (loading) return <div className="page-loading" role="status">{t("common.loading")}</div>;
  if (!me) return <Navigate to="/login" replace state={{ from: location.pathname }} />;
  if (permission && !can(me, permission, scope)) {
    return (
      <div className="card empty-state" role="alert">
        <h2>{t("errors.forbidden_title")}</h2>
        <p>{t("errors.forbidden")}</p>
      </div>
    );
  }
  return <>{children}</>;
}
