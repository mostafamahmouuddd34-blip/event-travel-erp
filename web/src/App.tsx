import { Route, Routes } from "react-router-dom";
import { RequireAuth } from "./auth/RequireAuth";
import { AppShell } from "./layout/AppShell";
import { LoginPage } from "./pages/LoginPage";
import { NotFoundPage } from "./pages/NotFoundPage";
import { DashboardPage } from "./modules/dashboard/DashboardPage";
import { UsersPage } from "./modules/users/UsersPage";
import { RolesPage } from "./modules/roles/RolesPage";
import { AuditPage } from "./modules/audit/AuditPage";
import { AccountPage } from "./modules/account/AccountPage";
import { EventsPage } from "./modules/events/EventsPage";
import { LeadsPage } from "./modules/leads/LeadsPage";
import { LeadDetailPage } from "./modules/leads/LeadDetailPage";
import { CompaniesPage } from "./modules/crm/CompaniesPage";
import { CompanyDetailPage } from "./modules/crm/CompanyDetailPage";
import { PipelinePage } from "./modules/pipeline/PipelinePage";
import { OpportunityDetailPage } from "./modules/pipeline/OpportunityDetailPage";

// Each module owns its folder under src/modules and is guarded by the same permission key
// the API checks.
export function App() {
  return (
    <Routes>
      <Route path="/login" element={<LoginPage />} />
      <Route
        element={
          <RequireAuth>
            <AppShell />
          </RequireAuth>
        }
      >
        <Route index element={<DashboardPage />} />
        <Route path="events" element={<RequireAuth permission="events.read"><EventsPage /></RequireAuth>} />
        <Route path="leads" element={<RequireAuth permission="leads.read"><LeadsPage /></RequireAuth>} />
        <Route path="leads/:id" element={<RequireAuth permission="leads.read"><LeadDetailPage /></RequireAuth>} />
        <Route path="companies" element={<RequireAuth permission="crm.read"><CompaniesPage /></RequireAuth>} />
        <Route path="companies/:id" element={<RequireAuth permission="crm.read"><CompanyDetailPage /></RequireAuth>} />
        <Route path="pipeline" element={<RequireAuth permission="pipeline.read"><PipelinePage /></RequireAuth>} />
        <Route path="pipeline/:id" element={<RequireAuth permission="pipeline.read"><OpportunityDetailPage /></RequireAuth>} />
        <Route path="staff" element={<RequireAuth permission="users.read"><UsersPage /></RequireAuth>} />
        <Route path="roles" element={<RequireAuth permission="roles.read"><RolesPage /></RequireAuth>} />
        <Route path="audit" element={<RequireAuth permission="audit.read"><AuditPage /></RequireAuth>} />
        <Route path="account" element={<AccountPage />} />
        <Route path="*" element={<NotFoundPage />} />
      </Route>
    </Routes>
  );
}
