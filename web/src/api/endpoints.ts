import { api } from "./client";
import type {
  AuditEntry,
  Dashboard,
  Department,
  ListResponse,
  Locale,
  LoginResponse,
  Me,
  Permission,
  Role,
  Scope,
  User,
} from "./types";

export const authApi = {
  login: (email: string, password: string) =>
    api<LoginResponse>("/auth/login", { method: "POST", body: { email, password } }),
  logout: () => api<void>("/auth/logout", { method: "POST" }),
  me: () => api<Me>("/auth/me"),
  updateMe: (changes: { full_name?: string; locale?: Locale }) =>
    api<{ full_name: string; locale: Locale }>("/auth/me", { method: "PATCH", body: changes }),
  changePassword: (current_password: string, new_password: string) =>
    api<void>("/auth/password", { method: "POST", body: { current_password, new_password } }),
};

export interface UserInput {
  email?: string;
  full_name?: string;
  password?: string;
  department?: string | null;
  manager_id?: string | null;
  locale?: Locale;
  is_active?: boolean;
  roles?: string[];
  username?: string | null;
  job_title?: string | null;
  extra_permissions?: Record<string, Scope>;
}

export interface RoleInput {
  name?: string;
  description?: string;
  permissions?: Record<string, Scope>;
}

export const usersApi = {
  list: () => api<ListResponse<User>>("/users").then((r) => r.data),
  get: (id: string) => api<User>(`/users/${encodeURIComponent(id)}`),
  create: (input: UserInput) => api<User>("/users", { method: "POST", body: input }),
  update: (id: string, input: UserInput) =>
    api<User>(`/users/${encodeURIComponent(id)}`, { method: "PATCH", body: input }),
  resetPassword: (id: string) =>
    api<{ temporary_password: string }>(`/users/${encodeURIComponent(id)}/reset-password`, { method: "POST" }),
};

export const rolesApi = {
  permissions: () => api<ListResponse<Permission>>("/permissions").then((r) => r.data),
  create: (input: RoleInput) => api<Role>("/roles", { method: "POST", body: input }),
  update: (code: string, input: RoleInput) => api<Role>(`/roles/${encodeURIComponent(code)}`, { method: "PATCH", body: input }),
  remove: (code: string) => api<void>(`/roles/${encodeURIComponent(code)}`, { method: "DELETE" }),
};

export const adminApi = {
  departments: () => api<ListResponse<Department>>("/departments").then((r) => r.data),
  roles: () => api<ListResponse<Role>>("/roles").then((r) => r.data),
  audit: (filters: { entity_type?: string; entity_id?: string; before_id?: string; limit?: number }) =>
    api<{ data: AuditEntry[]; next_before_id: string | null }>("/audit", { query: filters }),
  dashboard: () => api<Dashboard>("/dashboard"),
};
