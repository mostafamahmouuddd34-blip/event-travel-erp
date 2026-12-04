import type { Me, Scope } from "../api/types";

const rank: Record<Scope, number> = { own: 1, team: 2, department: 3, all: 4 };

// True when the user holds `permission` with at least `minimum` scope. Mirrors the server's
// check; the server still enforces it on every request.
export function can(me: Pick<Me, "permissions"> | null | undefined, permission: string, minimum: Scope = "own"): boolean {
  const scope = me?.permissions[permission];
  return scope !== undefined && rank[scope] >= rank[minimum];
}
