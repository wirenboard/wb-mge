/**
 * Unit tests for src/common/passwordOffer.ts: "Not now" on the offer to set a password, kept by
 * this browser.
 *
 * OFFER-001 - nothing stored: the offer has not been declined.
 * OFFER-002 - "Not now" is kept in localStorage and read back by the next page load.
 * OFFER-003 - forgetting it clears both the flag and the stored value.
 * OFFER-004 - a browser that refuses storage still dismisses the offer for this page load.
 *
 * The module reads localStorage when it is loaded, so each test stubs the storage first and then
 * imports a fresh copy.
 */

import { afterEach, beforeEach, describe, expect, it, vi } from 'vitest';

const STORAGE_KEY = 'wb-mge.password-offer-dismissed';

const makeStorage = () => {
  const items = new Map<string, string>();
  return {
    getItem: (key: string) => items.get(key) ?? null,
    setItem: (key: string, value: string) => {
      items.set(key, value);
    },
    removeItem: (key: string) => {
      items.delete(key);
    },
  };
};

describe('passwordOffer', () => {
  beforeEach(() => {
    vi.resetModules();
  });

  afterEach(() => {
    vi.unstubAllGlobals();
  });

  it('OFFER-001: with nothing stored the offer is not declined', async () => {
    vi.stubGlobal('localStorage', makeStorage());

    const { passwordOfferDismissed } = await import('@/common/passwordOffer');

    expect(passwordOfferDismissed.value).toBe(false);
  });

  it('OFFER-002: "Not now" is kept for the next page load', async () => {
    const storage = makeStorage();
    vi.stubGlobal('localStorage', storage);

    const first = await import('@/common/passwordOffer');
    first.dismissPasswordOffer();

    expect(first.passwordOfferDismissed.value).toBe(true);
    expect(storage.getItem(STORAGE_KEY)).toBe('true');

    vi.resetModules();
    const reloaded = await import('@/common/passwordOffer');
    expect(reloaded.passwordOfferDismissed.value).toBe(true);
  });

  it('OFFER-003: forgetting the answer offers it again', async () => {
    const storage = makeStorage();
    storage.setItem(STORAGE_KEY, 'true');
    vi.stubGlobal('localStorage', storage);

    const { passwordOfferDismissed, forgetPasswordOfferDismissal } = await import('@/common/passwordOffer');
    expect(passwordOfferDismissed.value).toBe(true);

    forgetPasswordOfferDismissal();

    expect(passwordOfferDismissed.value).toBe(false);
    expect(storage.getItem(STORAGE_KEY)).toBeNull();
  });

  it('OFFER-004: without storage "Not now" still holds for this page load', async () => {
    const refuse = () => {
      throw new Error('storage is off');
    };
    vi.stubGlobal('localStorage', { getItem: refuse, setItem: refuse, removeItem: refuse });

    const { passwordOfferDismissed, dismissPasswordOffer, forgetPasswordOfferDismissal } =
      await import('@/common/passwordOffer');
    expect(passwordOfferDismissed.value).toBe(false);

    expect(() => dismissPasswordOffer()).not.toThrow();
    expect(passwordOfferDismissed.value).toBe(true);

    expect(() => forgetPasswordOfferDismissal()).not.toThrow();
    expect(passwordOfferDismissed.value).toBe(false);
  });
});
