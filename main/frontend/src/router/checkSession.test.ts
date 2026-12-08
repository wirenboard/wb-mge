/**
 * Unit tests for the checkSession route guard.
 *
 * GUARD-001 — while the factory password is in place, every page leads to /login, keeping the page
 *             that was asked for in `redirect`.
 * GUARD-002 — while the factory password is in place, /login itself is let through: it is where
 *             the new password is set.
 * GUARD-003 — with a changed password /login sends a logged-in user on to the requested page.
 * GUARD-004 — without a session a protected page leads to /login with `redirect`.
 */

import { beforeEach, describe, expect, it, vi } from 'vitest';
import type { RouteLocation } from 'vue-router';

const makeRoute = (path: string, menuName?: string, query: Record<string, string> = {}) =>
  ({ path, query, meta: { requiresAuth: path !== '/login', menuName } }) as unknown as RouteLocation;

describe('checkSession', () => {
  beforeEach(() => {
    vi.resetModules();
  });

  // A logged-out guard probes /session, which answers 401 here.
  const loadGuard = async (session: boolean, passwordChange: boolean) => {
    vi.doMock('@/utils/api', () => ({ api: vi.fn().mockRejectedValue(new Error('unauthorized')) }));
    const sessionModule = await import('@/common/session');
    sessionModule.hasSession.value = session;
    sessionModule.passwordChangeRequired.value = passwordChange;
    const { checkSession } = await import('@/router/checkSession');
    return checkSession;
  };

  it('GUARD-001: the factory password keeps every page behind /login', async () => {
    const checkSession = await loadGuard(true, true);

    expect(await checkSession(makeRoute('/system', 'system'))).toEqual({ path: '/login', query: { redirect: 'system' } });
    expect(await checkSession(makeRoute('/', 'dashboard'))).toEqual({ path: '/login', query: undefined });
  });

  it('GUARD-002: the factory password leaves /login open', async () => {
    const checkSession = await loadGuard(true, true);

    expect(await checkSession(makeRoute('/login', undefined, { redirect: 'system' }))).toBeUndefined();
  });

  it('GUARD-003: a changed password sends the user from /login to the requested page', async () => {
    const checkSession = await loadGuard(true, false);

    expect(await checkSession(makeRoute('/login', undefined, { redirect: 'system' }))).toEqual({ path: 'system' });
    expect(await checkSession(makeRoute('/system', 'system'))).toBeUndefined();
  });

  it('GUARD-004: without a session a page leads to /login', async () => {
    const checkSession = await loadGuard(false, false);

    expect(await checkSession(makeRoute('/system', 'system'))).toEqual({ path: '/login', query: { redirect: 'system' } });
  });
});
