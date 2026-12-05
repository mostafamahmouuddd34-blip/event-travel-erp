// Shapes returned by the C++ API (see docs/api.md).

export type Scope = "own" | "team" | "department" | "all";
export type Locale = "en" | "ar";

export interface Me {
  id: string;
  email: string;
  full_name: string;
  locale: Locale;
  department_id: number | null;
  username?: string | null;
  job_title?: string | null;
  // Set after an administrator reset the password: the person picks a new one first.
  must_change_password?: boolean;
  permissions: Record<string, Scope>;
}

export interface LoginResponse {
  token: string;
  expires_at: string;
  user: { id: string; full_name: string; locale: Locale; must_change_password?: boolean };
}

export interface User {
  id: string;
  email: string;
  full_name: string;
  locale: Locale;
  is_active: boolean;
  manager_id: string | null;
  department: string | null;
  last_login_at: string | null;
  created_at: string;
  roles: string[];
  username: string | null;
  job_title: string | null;
  must_change_password: boolean;
  // Access given to this person on top of their roles.
  extra_permissions: Record<string, Scope>;
}

export interface Department {
  id: number;
  code: string;
  name: { en: string; ar: string };
}

export interface Role {
  code: string;
  name: string;
  description: string;
  is_system: boolean;
  user_count?: number;
  permissions: Record<string, Scope>;
}

export type PermissionAction = "view" | "create" | "edit" | "delete" | "approve" | "assign";
export const PERMISSION_ACTIONS: PermissionAction[] = ["view", "create", "edit", "delete", "approve", "assign"];

export interface Permission {
  key: string;
  module: string;
  action: PermissionAction;
  description: string;
}

export interface AuditEntry {
  id: string;
  action: string;
  entity_type: string;
  entity_id: string | null;
  actor: { id: string | null; name: string | null };
  before: Record<string, unknown> | null;
  after: Record<string, unknown> | null;
  ip: string | null;
  occurred_at: string;
}

export interface ActivityItem {
  id: string;
  action: string;
  entity_type: string;
  entity_id: string | null;
  actor_name: string | null;
  occurred_at: string;
}

export interface Dashboard {
  me: {
    full_name: string;
    department: string | null;
    last_login_at: string | null;
    session_expires_at: string | null;
    roles: string[];
  };
  access: Record<string, Scope>;
  my_activity: ActivityItem[];
  people?: {
    scope: Scope;
    total: number;
    active: number;
    locked: number;
    signed_in_7d: number;
    by_department: { department: string; count: number }[];
    recently_active: { id: string; full_name: string; last_login_at: string | null }[];
  };
  roles?: { code: string; active_users: number }[];
  security?: {
    scope: Scope;
    failed_logins_24h: number;
    logins_24h: number;
    changes_24h: number;
  };
  recent_activity?: ActivityItem[];
  leads?: {
    scope: Scope;
    open: number;
    unassigned: number;
    mine_open: number;
    by_status: Record<string, number>;
  };
  pipeline?: {
    scope: Scope;
    open_count: number;
    open_totals: Record<string, string>;
    weighted_totals: Record<string, string>;
    won_this_month_count: number;
    won_this_month_totals: Record<string, string>;
  };
  tasks?: { open: number; overdue: number; due_soon: number; next: import("./sales").Activity[] };
  upcoming_events?: {
    id: string;
    name: string;
    city: string;
    country: string;
    start_date: string;
    end_date: string;
    status: import("./sales").EventStatus;
    lead_count: number;
  }[];
  inventory?: {
    rooms: number;
    sold: number;
    held: number;
    at_risk: number;
    exposure_totals?: Record<string, string>;
    releasing_soon: import("./hotels").RoomBlock[];
  };
  quotes?: {
    scope: Scope;
    draft: number;
    pending: number;
    approved: number;
    sent: number;
    accepted_this_month: number;
    waiting_for_me: number;
  };
  bookings?: {
    scope: Scope;
    pending: number;
    processing: number;
    confirmed: number;
    awaiting_booking: number;
    rooms_unconfirmed: number;
    rooms_unnamed: number;
    rooming_due: {
      id: string;
      number: number;
      label: string;
      company: string;
      event: string | null;
      rooming_due: string;
      rooms_total: number;
      rooms_named: number;
    }[];
  };
}

export interface ListResponse<T> {
  data: T[];
}
