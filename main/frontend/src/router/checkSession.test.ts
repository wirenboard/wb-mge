/**
 * Unit tests for the checkSession route guard.
 *
 * GUARD-001 - while the device has no password and the offer to set one was not declined, every
 *             page leads to /login, keeping the page that was asked for in `redirect`.
 * GUARD-002 - then /login itself is let through: it is where the password is offered.
 * GUARD-003 - with a password set /login sends a logged-in user on to the requested page.
 * GUARD-004 - without a session a protected page leads to /login with `redirect`.
 * GUARD-005 - without a password but with the offer declined ("Not now"), the pages are open and
 *             /login sends the user on to the requested page.
 */

import { afterEach, beforeEach, describe, expect, it, vi } from 'vitest';
import type { RouteLocation } from 'vue-router';
import { makeMemoryStorage } from '@/common/__fixtures__/memoryStorage';

const makeRoute = (path: string, menuName?: string, query: Record<string, string> = {}) =>
  ({ path, query, meta: { requiresAuth: path !== '/login', menuName } }) as unknown as RouteLocation;

describe('checkSession', () => {
  beforeEach(() => {
    vi.resetModules();
    // passwordOffer.ts reads localStorage when it loads; the unit tests run in node, which has none.
    vi.stubGlobal('localStorage', makeMemoryStorage());
  });

  afterEach(() => {
    vi.unstubAllGlobals();
  });

  // A logged-out guard probes /session, which answers 401 here.
  const loadGuard = async (session: boolean, passwordSet: boolean, offerDismissed = false) => {
    vi.doMock('@/utils/api', () => ({ api: vi.fn().mockRejectedValue(new Error('unauthorized')) }));
    const sessionModule = await import('@/common/session');
    sessionModule.hasSession.value = session;
    sessionModule.passwordSet.value = passwordSet;
    const offerModule = await import('@/common/passwordOffer');
    offerModule.passwordOfferDismissed.value = offerDismissed;
    const { checkSession } = await import('@/router/checkSession');
    return checkSession;
  };

  it('GUARD-001: a device without a password keeps every page behind the offer on /login', async () => {
    const checkSession = await loadGuard(true, false);

    expect(await checkSession(makeRoute('/system', 'system'))).toEqual({ path: '/login', query: { redirect: 'system' } });
    expect(await checkSession(makeRoute('/', 'dashboard'))).toEqual({ path: '/login', query: undefined });
  });

  it('GUARD-002: a device without a password leaves /login open', async () => {
    const checkSession = await loadGuard(true, false);

    expect(await checkSession(makeRoute('/login', undefined, { redirect: 'system' }))).toBeUndefined();
  });

  it('GUARD-003: with a password set the user goes from /login to the requested page', async () => {
    const checkSession = await loadGuard(true, true);

    expect(await checkSession(makeRoute('/login', undefined, { redirect: 'system' }))).toEqual({ path: 'system' });
    expect(await checkSession(makeRoute('/system', 'system'))).toBeUndefined();
  });

  it('GUARD-004: without a session a page leads to /login', async () => {
    const checkSession = await loadGuard(false, true);

    expect(await checkSession(makeRoute('/system', 'system'))).toEqual({ path: '/login', query: { redirect: 'system' } });
  });

  it('GUARD-005: "Not now" opens the pages of a device without a password', async () => {
    const checkSession = await loadGuard(true, false, true);

    expect(await checkSession(makeRoute('/system', 'system'))).toBeUndefined();
    expect(await checkSession(makeRoute('/login', undefined, { redirect: 'system' }))).toEqual({ path: 'system' });
  });
});
