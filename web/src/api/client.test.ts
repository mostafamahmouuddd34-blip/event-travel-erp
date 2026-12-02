import { api, ApiError, setUnauthorizedHandler, tokenStore } from "./client";

function respond(status: number, body: unknown) {
  return vi.fn().mockImplementation(async () => new Response(body === undefined ? null : JSON.stringify(body), { status }));
}

describe("api client", () => {
  afterEach(() => {
    vi.unstubAllGlobals();
    tokenStore.set(null);
    setUnauthorizedHandler(null);
  });

  it("sends the bearer token and parses JSON", async () => {
    tokenStore.set("abc");
    const fetchMock = respond(200, { ok: true });
    vi.stubGlobal("fetch", fetchMock);
    await expect(api("/auth/me")).resolves.toEqual({ ok: true });
    expect(fetchMock.mock.calls[0][0]).toBe("/api/v1/auth/me");
    expect(fetchMock.mock.calls[0][1].headers.Authorization).toBe("Bearer abc");
  });

  it("turns API errors into ApiError with the server's code", async () => {
    vi.stubGlobal("fetch", respond(403, { error: { code: "cannot_grant", message: "no" } }));
    await expect(api("/users", { method: "POST", body: {} })).rejects.toMatchObject({ status: 403, code: "cannot_grant" });
  });

  it("signals an expired session, except on the sign-in call itself", async () => {
    const handler = vi.fn();
    setUnauthorizedHandler(handler);
    vi.stubGlobal("fetch", respond(401, { error: { code: "unauthenticated", message: "" } }));
    await expect(api("/dashboard")).rejects.toBeInstanceOf(ApiError);
    expect(handler).toHaveBeenCalledTimes(1);
    await expect(api("/auth/login", { method: "POST", body: {} })).rejects.toBeInstanceOf(ApiError);
    expect(handler).toHaveBeenCalledTimes(1);
  });

  it("reports network failures as network_error", async () => {
    vi.stubGlobal("fetch", vi.fn().mockRejectedValue(new TypeError("offline")));
    await expect(api("/health")).rejects.toMatchObject({ status: 0, code: "network_error" });
  });
});
