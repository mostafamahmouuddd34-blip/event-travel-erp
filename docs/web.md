# Web app

React 18 + TypeScript, bundled by Vite. Served by `erp-server` in production (`ERP_WEB_ROOT`),
by the Vite dev server in development (`npm run dev`, `/api` proxied to the C++ server).

## Structure

```
web/src/api/        fetch client (bearer token, typed ApiError), endpoint functions, API types
web/src/auth/       AuthProvider (session, current user), RequireAuth guard, can() permission check
web/src/i18n/       en.json, ar.json, language switching, date and number formatting
web/src/layout/     app shell (sidebar, top bar), language toggle
web/src/components/ shared UI: Card, Field, Dialog, Badge, Stat, error and notice messages
web/src/modules/    one folder per area: dashboard, events, leads, crm, pipeline, activities,
                    users, roles, audit, account (sales/ holds shared badges and pickers)
web/e2e/            Playwright tests against the real server and database
```

## Sessions

The session token from `POST /auth/login` is kept in `sessionStorage`: it survives a reload but
not closing the tab, and it is sent only as an `Authorization` header to the same origin. Any
`401` from the API clears it and returns to the sign-in page. The server's Content-Security-Policy
allows scripts and styles from the app's own origin only.

## Permissions in the interface

`can(me, "permission", "scope")` mirrors the server's rule. Menu items, pages (`RequireAuth
permission=…`), buttons and dashboard sections use it, so people only see what they can use.
The dashboard goes further: the server decides which sections to send.

## Arabic and right-to-left

- Every visible string lives in `en.json` and `ar.json`; a unit test fails if the two files differ
  in keys, or if an Arabic value is missing or left in English.
- Switching language sets `<html lang dir>`; the CSS uses logical properties (`margin-inline-start`,
  `inset-inline-end`, `text-align: start`) so the whole layout mirrors without separate styles.
- The chosen language is saved on the user's profile (`PATCH /auth/me`) and follows them to any
  device. Before sign-in, the browser's language decides.
- Emails, IDs and IP addresses are marked `dir="ltr"` so they read correctly inside Arabic text.
  Numbers and dates use Western digits in both languages.
- API error codes are translated on the client (`errors.<code>`), so messages are always in the
  user's language.

## Cost and printing

Screens never compute who may see supplier cost: the API leaves cost fields out for people
without `pricing.cost.read`, and the pages show them only when present (with `can(me,
"pricing.cost.read")` deciding the column headers). A quote page prints as a clean proposal:
navigation, buttons and internal cost are hidden by the `@media print` rules in `styles.css`
(`.no-print`, `.print-only`).

## Bookings and vouchers

The booking page groups the rooming list by hotel and room, folding runs of three or more empty
rooms into one row. The rooming list downloads as a CSV through `bookingsApi.downloadRoomingList`
(the request needs the sign-in token, so it is fetched and saved rather than linked). Vouchers
live at `/bookings/{id}/vouchers`: one card per room that the hotel confirmed and that has
guests, printed one per page.

## Adding a screen

1. Add API calls to `src/api/endpoints.ts` and types to `src/api/types.ts`.
2. Create `src/modules/<area>/<Area>Page.tsx`; use TanStack Query for loading and mutations.
3. Register the route in `src/App.tsx`, wrapped in `RequireAuth permission="<key>"`.
4. Add a menu item in `src/layout/AppShell.tsx` with the same permission.
5. Add every string to both `en.json` and `ar.json`.
6. Add a Playwright test in `web/e2e/` that exercises it against the real API.
