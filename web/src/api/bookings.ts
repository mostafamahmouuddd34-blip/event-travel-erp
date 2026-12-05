// Types and calls for booking operations: bookings, hotel rooms and the rooming list.
import { api, ApiError, tokenStore } from "./client";
import type { PersonRef } from "./sales";

export const BOOKING_STATUSES = ["pending", "processing", "confirmed", "completed", "cancelled"] as const;
export type BookingStatus = (typeof BOOKING_STATUSES)[number];
export const PAYMENT_STATUSES = ["unpaid", "deposit", "paid", "refunded"] as const;
export type PaymentStatus = (typeof PAYMENT_STATUSES)[number];
// start, confirm, reopen and complete move a booking along; assign seats guests without a room.
export type BookingAction = "start" | "confirm" | "reopen" | "complete" | "cancel" | "assign";

export interface BookingRoom {
  id: string;
  rooms: number;
  occupancy: number;
  confirmation_no: string | null;
  confirmed_at: string | null;
  named_rooms: number;
  guest_count: number;
  rooming_due: string;
  room_block: {
    id: string;
    room_type: string;
    check_in: string;
    check_out: string;
    release_date: string | null;
    breakfast: boolean;
    cancellation_terms: string | null;
    hotel: {
      id: string;
      name: string;
      stars: number | null;
      city: string;
      state: string | null;
      postal_code: string | null;
      country: string;
      address: string | null;
      phone: string | null;
      email: string | null;
      is_demo: boolean;
    };
  };
}

export interface Guest {
  id: string;
  full_name: string;
  email: string | null;
  phone: string | null;
  nationality: string | null;
  booking_room_id: string | null;
  room_no: number | null;
  arrival: string | null;
  departure: string | null;
  requests: string | null;
}

export interface Booking {
  id: string;
  number: number;
  label: string;
  status: BookingStatus;
  notes: string | null;
  cancel_reason: string | null;
  payment_status: PaymentStatus;
  amount_paid: string;
  guests_expected: number | null;
  special_requests: string | null;
  // Sample record for demonstration, never a real booking.
  is_demo: boolean;
  started_at: string | null;
  confirmed_at: string | null;
  cancelled_at: string | null;
  completed_at: string | null;
  rooms_total: number;
  rooms_confirmed: number;
  rooms_named: number;
  guest_count: number;
  unassigned_count: number;
  check_in: string | null;
  check_out: string | null;
  rooming_due: string | null;
  quote: { id: string; number: number; version: number; total: string; currency: string };
  lead: { id: string; company_name: string; contact_name: string | null } | null;
  opportunity: {
    id: string;
    title: string;
    owner_id: string;
    company: { id: string; name: string };
    contact: { id: string; full_name: string; email: string | null; phone: string | null } | null;
    event: { id: string; name: string; start_date: string; end_date: string; city: string; venue: string | null } | null;
  };
  owner: PersonRef;
  assignee: PersonRef | null;
  created_at: string;
  updated_at: string;
  rooms?: BookingRoom[];
  guests?: Guest[];
}

type Query = Record<string, string | number | undefined | null>;
type Input = Record<string, unknown>;
const id = (value: string) => encodeURIComponent(value);

export const bookingsApi = {
  list: (query?: Query) => api<{ data: Booking[] }>("/bookings", { query }).then((r) => r.data),
  create: (input: Input) => api<Booking>("/bookings", { method: "POST", body: input }),
  get: (bookingId: string) => api<Booking>(`/bookings/${id(bookingId)}`),
  update: (bookingId: string, input: Input) => api<Booking>(`/bookings/${id(bookingId)}`, { method: "PATCH", body: input }),
  updateRoom: (bookingId: string, roomId: string, input: Input) =>
    api<Booking>(`/bookings/${id(bookingId)}/rooms/${id(roomId)}`, { method: "PATCH", body: input }),
  addGuest: (bookingId: string, input: Input) => api<Booking>(`/bookings/${id(bookingId)}/guests`, { method: "POST", body: input }),
  importGuests: (bookingId: string, text: string) =>
    api<Booking>(`/bookings/${id(bookingId)}/guests/import`, { method: "POST", body: { text } }),
  updateGuest: (bookingId: string, guestId: string, input: Input) =>
    api<Booking>(`/bookings/${id(bookingId)}/guests/${id(guestId)}`, { method: "PATCH", body: input }),
  deleteGuest: (bookingId: string, guestId: string) =>
    api<Booking>(`/bookings/${id(bookingId)}/guests/${id(guestId)}`, { method: "DELETE" }),
  act: (bookingId: string, action: BookingAction, body?: Input) =>
    api<Booking>(`/bookings/${id(bookingId)}/${action}`, { method: "POST", body: body ?? {} }),

  // The rooming list as a CSV file for the hotel. It needs the sign-in token, so it is fetched
  // and handed to the browser as a download rather than opened as a link.
  async downloadRoomingList(booking: Booking, roomId?: string) {
    const query = roomId ? `?room_id=${id(roomId)}` : "";
    const headers: Record<string, string> = {};
    const token = tokenStore.get();
    if (token) headers.Authorization = `Bearer ${token}`;
    const res = await fetch(`/api/v1/bookings/${id(booking.id)}/rooming-list.csv${query}`, { headers });
    if (!res.ok) throw new ApiError(res.status, "http_" + res.status, res.statusText);
    const url = URL.createObjectURL(await res.blob());
    const link = document.createElement("a");
    link.href = url;
    link.download = `rooming-list-${booking.label}.csv`;
    document.body.appendChild(link);
    link.click();
    link.remove();
    setTimeout(() => URL.revokeObjectURL(url), 1000);
  },
};

// Rooms of a set that still have space, for choosing where a guest sleeps.
export function freeRooms(room: BookingRoom, guests: Guest[], exceptGuestId?: string): number[] {
  const count = new Map<number, number>();
  for (const g of guests) {
    if (g.booking_room_id === room.id && g.room_no && g.id !== exceptGuestId) count.set(g.room_no, (count.get(g.room_no) ?? 0) + 1);
  }
  const free: number[] = [];
  for (let no = 1; no <= room.rooms; no++) if ((count.get(no) ?? 0) < room.occupancy) free.push(no);
  return free;
}

// Guests grouped by room number within one set of rooms, empty rooms included.
export function roomsOf(room: BookingRoom, guests: Guest[]): { no: number; guests: Guest[] }[] {
  const out: { no: number; guests: Guest[] }[] = [];
  for (let no = 1; no <= room.rooms; no++) {
    out.push({ no, guests: guests.filter((g) => g.booking_room_id === room.id && g.room_no === no) });
  }
  return out;
}
