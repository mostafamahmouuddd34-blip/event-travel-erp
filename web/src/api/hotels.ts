// Types and calls for hotel sourcing, pricing and quotes.
import { api } from "./client";
import type { PersonRef } from "./sales";

export interface Hotel {
  id: string;
  name: string;
  city: string;
  country: string;
  address: string | null;
  state: string | null;
  postal_code: string | null;
  // Sample record for demonstration, never a real hotel.
  is_demo: boolean;
  stars: number | null;
  website: string | null;
  phone: string | null;
  email: string | null;
  contact_name: string | null;
  notes: string | null;
  active: boolean;
  owner: PersonRef;
  block_count: number;
  upcoming_rooms: number;
  created_at: string;
  updated_at: string;
  blocks?: RoomBlock[];
}

export const BLOCK_STATUSES = ["tentative", "contracted", "released"] as const;
export type BlockStatus = (typeof BLOCK_STATUSES)[number];

export interface RoomBlock {
  id: string;
  room_type: string;
  rooms: number;
  check_in: string;
  check_out: string;
  nights: number;
  // Supplier cost: only present for people who may see cost (pricing.cost.read).
  net_rate?: string;
  exposure?: string;
  currency: string;
  breakfast: boolean;
  distance_km: string | null;
  release_date: string | null;
  days_to_release: number | null;
  attrition_pct: number;
  cancellation_terms: string | null;
  status: BlockStatus;
  notes: string | null;
  list_rate: string;
  sold: number;
  held: number;
  available: number;
  at_risk: number;
  hotel: { id: string; name: string; city: string; state?: string | null; stars: number | null; is_demo?: boolean };
  event: { id: string; name: string; start_date: string; end_date: string; city: string };
  owner: PersonRef;
  created_at: string;
  updated_at: string;
}

export interface PriceRule {
  event: { id: string; name: string; start_date: string; city: string } | null;
  markup_pct: string;
  floor_pct: string;
  discount_limit_pct: string;
  updated_by: PersonRef | null;
  updated_at: string;
}

export interface FxRate {
  currency: string;
  usd_rate: string;
  updated_by: PersonRef | null;
  updated_at: string;
}

export interface PricingState {
  default: PriceRule;
  events: PriceRule[];
  fx: FxRate[];
}

export const QUOTE_STATUSES = ["draft", "pending_approval", "approved", "sent", "accepted", "declined", "superseded"] as const;
export type QuoteStatus = (typeof QUOTE_STATUSES)[number];
export const LINE_KINDS = ["room", "transfer", "pass", "meeting", "other"] as const;
export type LineKind = (typeof LINE_KINDS)[number];
export type MarginBand = "healthy" | "low" | "below_floor" | "none";

export interface QuoteLine {
  id: string;
  position: number;
  kind: LineKind;
  description: string;
  quantity: number;
  nights: number;
  unit_cost?: string;
  unit_price: string;
  line_total: string;
  room_block: {
    id: string;
    room_type: string;
    check_in: string;
    check_out: string;
    breakfast: boolean;
    hotel: { id: string; name: string; stars: number | null };
  } | null;
}

export interface Quote {
  booking_id: string | null;
  id: string;
  number: number;
  version: number;
  label: string;
  status: QuoteStatus;
  currency: string;
  valid_until: string | null;
  discount_pct: string;
  notes: string | null;
  cost_total?: string;
  margin?: string;
  margin_pct?: string | null;
  subtotal: string;
  discount_total: string;
  total: string;
  margin_band: MarginBand;
  floor_pct: string;
  discount_limit_pct: string;
  needs_discount_approval: boolean;
  needs_floor_approval: boolean;
  discount_approved_by: PersonRef | null;
  floor_approved_by: PersonRef | null;
  can_approve: boolean;
  review_note: string | null;
  decline_reason: string | null;
  submitted_at: string | null;
  approved_at: string | null;
  sent_at: string | null;
  decided_at: string | null;
  line_count: number;
  opportunity: {
    id: string;
    title: string;
    stage: string;
    owner_id: string;
    company: { id: string; name: string };
    contact: { id: string; full_name: string; email: string | null } | null;
    event: { id: string; name: string; start_date: string; end_date: string; city: string } | null;
  };
  owner: PersonRef;
  created_at: string;
  updated_at: string;
  lines?: QuoteLine[];
}

export type QuoteAction = "submit" | "reopen" | "approve" | "reject" | "send" | "accept" | "decline" | "revise";

type Query = Record<string, string | number | undefined | null>;
type Input = Record<string, unknown>;
const id = (value: string) => encodeURIComponent(value);
const list = <T,>(path: string, query?: Query) => api<{ data: T[] }>(path, { query }).then((r) => r.data);

export const hotelsApi = {
  list: (query?: Query) => list<Hotel>("/hotels", query),
  get: (hotelId: string) => api<Hotel>(`/hotels/${id(hotelId)}`),
  create: (input: Input) => api<Hotel>("/hotels", { method: "POST", body: input }),
  update: (hotelId: string, input: Input) => api<Hotel>(`/hotels/${id(hotelId)}`, { method: "PATCH", body: input }),
};

export const blocksApi = {
  list: (query?: Query) => list<RoomBlock>("/room-blocks", query),
  get: (blockId: string) => api<RoomBlock>(`/room-blocks/${id(blockId)}`),
  create: (input: Input) => api<RoomBlock>("/room-blocks", { method: "POST", body: input }),
  update: (blockId: string, input: Input) => api<RoomBlock>(`/room-blocks/${id(blockId)}`, { method: "PATCH", body: input }),
};

export const pricingApi = {
  get: () => api<PricingState>("/pricing"),
  putRule: (input: Input) => api<PricingState>("/pricing/rules", { method: "PUT", body: input }),
  deleteRule: (eventId: string) => api<PricingState>(`/pricing/rules/${id(eventId)}`, { method: "DELETE" }),
  putRate: (currency: string, usdRate: string) =>
    api<PricingState>("/pricing/fx", { method: "PUT", body: { currency, usd_rate: usdRate } }),
};

export const quotesApi = {
  list: (query?: Query) => list<Quote>("/quotes", query),
  get: (quoteId: string) => api<Quote>(`/quotes/${id(quoteId)}`),
  create: (input: Input) => api<Quote>("/quotes", { method: "POST", body: input }),
  update: (quoteId: string, input: Input) => api<Quote>(`/quotes/${id(quoteId)}`, { method: "PATCH", body: input }),
  addLine: (quoteId: string, input: Input) => api<Quote>(`/quotes/${id(quoteId)}/lines`, { method: "POST", body: input }),
  updateLine: (quoteId: string, lineId: string, input: Input) =>
    api<Quote>(`/quotes/${id(quoteId)}/lines/${id(lineId)}`, { method: "PATCH", body: input }),
  deleteLine: (quoteId: string, lineId: string) =>
    api<Quote>(`/quotes/${id(quoteId)}/lines/${id(lineId)}`, { method: "DELETE" }),
  act: (quoteId: string, action: QuoteAction, body?: Input) =>
    api<Quote>(`/quotes/${id(quoteId)}/${action}`, { method: "POST", body: body ?? {} }),
};
