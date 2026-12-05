// Types and calls for the sales core: events, CRM, leads, pipeline and activities.
import { api } from "./client";

export interface PersonRef {
  id: string;
  full_name: string;
}

export type EventStatus = "draft" | "approved" | "archived";

export interface TradeEvent {
  id: string;
  name: string;
  industry: string | null;
  city: string;
  country: string;
  venue: string | null;
  start_date: string;
  end_date: string;
  website: string | null;
  organizer: string | null;
  expected_visitors: number | null;
  expected_exhibitors: number | null;
  status: EventStatus;
  notes: string | null;
  owner: PersonRef;
  approved_by: PersonRef | null;
  approved_at: string | null;
  lead_count: number;
  opportunity_count: number;
  created_at: string;
  updated_at: string;
}

export interface EventRef {
  id: string;
  name: string;
  start_date: string;
  city: string;
}

export interface Contact {
  id: string;
  company_id: string;
  company_name: string;
  full_name: string;
  job_title: string | null;
  email: string | null;
  phone: string | null;
  locale: "en" | "ar";
  is_primary: boolean;
  notes: string | null;
  created_at: string;
  updated_at: string;
}

export interface Company {
  id: string;
  name: string;
  industry: string | null;
  country: string | null;
  city: string | null;
  website: string | null;
  phone: string | null;
  email: string | null;
  notes: string | null;
  owner: PersonRef;
  contact_count: number;
  primary_contact: { id: string; full_name: string; email: string | null; phone: string | null } | null;
  open_opportunities: number;
  created_at: string;
  updated_at: string;
  contacts?: Contact[];
  opportunities?: Opportunity[];
}

export const LEAD_STATUSES = ["new", "contacted", "qualified", "disqualified", "converted"] as const;
export type LeadStatus = (typeof LEAD_STATUSES)[number];
export const LEAD_SOURCES = ["research", "exhibitor_list", "referral", "website", "inbound", "import", "other"] as const;
export type LeadSource = (typeof LEAD_SOURCES)[number];

export interface Lead {
  id: string;
  company_name: string;
  contact_name: string | null;
  contact_title: string | null;
  contact_email: string | null;
  contact_phone: string | null;
  country: string | null;
  industry: string | null;
  website: string | null;
  source: LeadSource;
  status: LeadStatus;
  disqualify_reason: string | null;
  notes: string | null;
  event: EventRef | null;
  owner: PersonRef | null;
  created_by: PersonRef;
  company_id: string | null;
  opportunity_id: string | null;
  converted_at: string | null;
  next_task_due: string | null;
  created_at: string;
  updated_at: string;
}

export const STAGES = ["prospecting", "proposal", "negotiation", "won", "lost"] as const;
export type Stage = (typeof STAGES)[number];
export const OPEN_STAGES: Stage[] = ["prospecting", "proposal", "negotiation"];

export interface Opportunity {
  id: string;
  title: string;
  stage: Stage;
  estimated_value: string;
  currency: string;
  rooms: number | null;
  nights: number | null;
  expected_close: string | null;
  lost_reason: string | null;
  closed_at: string | null;
  notes: string | null;
  company: { id: string; name: string };
  contact: { id: string; full_name: string; email: string | null; phone: string | null } | null;
  event: EventRef | null;
  lead_id: string | null;
  owner: PersonRef;
  created_at: string;
  updated_at: string;
}

export type ActivityKind = "call" | "email" | "meeting" | "note" | "task";
export type EntityType = "lead" | "company" | "opportunity";

export interface Activity {
  id: string;
  entity_type: EntityType;
  entity_id: string;
  entity_label: string | null;
  kind: ActivityKind;
  subject: string;
  body: string | null;
  due_at: string | null;
  done_at: string | null;
  overdue: boolean;
  owner: PersonRef;
  created_by: PersonRef;
  created_at: string;
  updated_at: string;
}

export interface PipelineSummary {
  stages: Record<Stage, { count: number; totals: Record<string, string>; probability: number }>;
}

export interface Assignee {
  id: string;
  full_name: string;
  department: string | null;
}

type Query = Record<string, string | number | undefined | null>;
type Input = Record<string, unknown>;
const id = (value: string) => encodeURIComponent(value);
const list = <T,>(path: string, query?: Query) => api<{ data: T[] }>(path, { query }).then((r) => r.data);

export const eventsApi = {
  list: (query?: Query) => list<TradeEvent>("/events", query),
  get: (eventId: string) => api<TradeEvent>(`/events/${id(eventId)}`),
  create: (input: Input) => api<TradeEvent>("/events", { method: "POST", body: input }),
  update: (eventId: string, input: Input) => api<TradeEvent>(`/events/${id(eventId)}`, { method: "PATCH", body: input }),
  setStatus: (eventId: string, status: EventStatus) =>
    api<TradeEvent>(`/events/${id(eventId)}/status`, { method: "POST", body: { status } }),
};

export const crmApi = {
  list: (query?: Query) => list<Company>("/companies", query),
  get: (companyId: string) => api<Company>(`/companies/${id(companyId)}`),
  create: (input: Input) => api<Company>("/companies", { method: "POST", body: input }),
  update: (companyId: string, input: Input) =>
    api<Company>(`/companies/${id(companyId)}`, { method: "PATCH", body: input }),
  addContact: (companyId: string, input: Input) =>
    api<Contact>(`/companies/${id(companyId)}/contacts`, { method: "POST", body: input }),
  updateContact: (contactId: string, input: Input) =>
    api<Contact>(`/contacts/${id(contactId)}`, { method: "PATCH", body: input }),
};

export const leadsApi = {
  list: (query?: Query) => list<Lead>("/leads", query),
  get: (leadId: string) => api<Lead>(`/leads/${id(leadId)}`),
  create: (input: Input) => api<Lead>("/leads", { method: "POST", body: input }),
  update: (leadId: string, input: Input) => api<Lead>(`/leads/${id(leadId)}`, { method: "PATCH", body: input }),
  assign: (leadId: string, ownerId: string | null) =>
    api<Lead>(`/leads/${id(leadId)}/assign`, { method: "POST", body: { owner_id: ownerId } }),
  convert: (leadId: string, input: Input) =>
    api<{ lead: Lead; company_id: string; contact_id: string | null; opportunity: Opportunity }>(
      `/leads/${id(leadId)}/convert`,
      { method: "POST", body: input },
    ),
  assignees: (module: "leads" | "crm" | "pipeline" | "bookings") => list<Assignee>("/assignees", { module }),
};

export const pipelineApi = {
  list: (query?: Query) => list<Opportunity>("/opportunities", query),
  get: (oppId: string) => api<Opportunity>(`/opportunities/${id(oppId)}`),
  create: (input: Input) => api<Opportunity>("/opportunities", { method: "POST", body: input }),
  update: (oppId: string, input: Input) =>
    api<Opportunity>(`/opportunities/${id(oppId)}`, { method: "PATCH", body: input }),
  summary: (query?: Query) => api<PipelineSummary>("/pipeline/summary", { query }),
};

export const activitiesApi = {
  list: (entityType: EntityType, entityId: string) =>
    list<Activity>("/activities", { entity_type: entityType, entity_id: entityId }),
  myTasks: () => list<Activity>("/activities/tasks"),
  create: (input: Input) => api<Activity>("/activities", { method: "POST", body: input }),
  update: (activityId: string, input: Input) =>
    api<Activity>(`/activities/${id(activityId)}`, { method: "PATCH", body: input }),
};
