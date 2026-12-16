/**
 * Integration tests for Login.vue: the login form, the wait after too many failed attempts and the
 * offer to set a username and password on a device that has no password. The device (api), the
 * alerts and localStorage are stubbed.
 *
 * LOGIN-I-001 - a login on a device with a password goes straight to the requested page.
 * LOGIN-I-002 - a login answered "no password set" records it and goes on; the router guard, not
 *               this page, brings the offer back.
 * LOGIN-I-003 - a refused login that carries retry_after says how long to wait, not "wrong password".
 * LOGIN-I-004 - a device without a password gets the offer: username, password, repeat, "Not now",
 *               and no sign-in form and no logout link.
 * LOGIN-I-005 - the credentials can only be saved once the username is valid and the password is long
 *               enough and repeated; a wrong username and a repeat that differs are named.
 * LOGIN-I-006 - a password equal to the username is refused on the page.
 * LOGIN-I-007 - saving posts the username and password to /settings (the device answers with the
 *               session cookie, so no login follows), records the password and goes on.
 * LOGIN-I-008 - a refusal of the device is shown in words and keeps the offer on the page.
 * LOGIN-I-009 - "Not now" is kept in this browser and goes on to the requested page, posting nothing.
 * LOGIN-I-010 - once the offer was declined in this browser, the page shows the sign-in form.
 */

import { describe, it, expect, vi, beforeEach, afterEach } from 'vitest';
import { mount, flushPromises } from '@vue/test-utils';
import { createI18n } from 'vue-i18n';
import { createRouter, createMemoryHistory } from 'vue-router';
import { messages } from '@/i18n/messages';
import { passwordOfferDismissed } from '@/common/passwordOffer';
import { hasSession, passwordSet } from '@/common/session';

const { apiMock, showAlertMock, ApiErrorMock } = vi.hoisted(() => {
  class ApiErrorMock extends Error {
    readonly deviceError?: string;

    constructor(deviceError?: string) {
      super(deviceError ?? 'request_rejected');
      this.deviceError = deviceError;
    }
  }
  return { apiMock: vi.fn(), showAlertMock: vi.fn(), ApiErrorMock };
});

vi.mock('@/utils/api', () => ({ api: apiMock, ApiError: ApiErrorMock }));

vi.mock('@/common/alert', () => ({
  useAlerts: () => ({ alerts: [], showAlert: showAlertMock }),
}));

// @/i18n reads localStorage at module scope, which happy-dom does not provide here.
vi.mock('@/i18n', () => ({
  changeLang: vi.fn(),
  languages: { en: 'English', ru: 'Русский', kk: 'Қазақша', it: 'Italiano', de: 'Deutsch' },
}));

const i18n = createI18n({ legacy: false, locale: 'en', messages, missingWarn: false, fallbackWarn: false });

const makeRouter = () => createRouter({
  history: createMemoryHistory(),
  routes: [
    { path: '/', component: { template: '<div/>' } },
    { path: '/login', component: { template: '<div/>' } },
    { path: '/logout', component: { template: '<div/>' } },
    { path: '/system', component: { template: '<div/>' } },
  ],
});

// The device's answers by endpoint; a function answer may throw to stand for a refusal.
const answer = (answers: Record<string, unknown>) => {
  apiMock.mockImplementation(async (url: string) => {
    const reply = answers[url];
    return typeof reply === 'function' ? (reply as () => unknown)() : reply;
  });
};

const mountLogin = async () => {
  const { default: Login } = await import('@/views/Login.vue');
  const router = makeRouter();
  await router.push('/login?redirect=system');
  await router.isReady();
  const wrapper = mount(Login, { global: { plugins: [i18n, router] } });
  await flushPromises();
  return { wrapper, router };
};

const signIn = async (wrapper: Awaited<ReturnType<typeof mountLogin>>['wrapper'], login = 'admin', pass = 'operator12') => {
  await wrapper.find('#username').setValue(login);
  await wrapper.find('#password').setValue(pass);
  await wrapper.find('form').trigger('submit');
  await flushPromises();
};

const fillCredentials = async (
  wrapper: Awaited<ReturnType<typeof mountLogin>>['wrapper'],
  login: string,
  pass: string,
  repeat = pass,
) => {
  await wrapper.find('#new-username').setValue(login);
  await wrapper.find('#new-password').setValue(pass);
  await wrapper.find('#repeat-password').setValue(repeat);
};

const saveButton = (wrapper: Awaited<ReturnType<typeof mountLogin>>['wrapper']) =>
  wrapper.find('button[type="submit"]').element as HTMLButtonElement;

const OFFER_STORAGE_KEY = 'wb-mge.password-offer-dismissed';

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

// The state the page opens in on a device without a password: /session answered 200 with
// password_set false and the offer was not declined in this browser.
const openWithoutPassword = () => {
  hasSession.value = true;
  passwordSet.value = false;
};

describe('Login.vue', () => {
  let storage: ReturnType<typeof makeStorage>;

  beforeEach(() => {
    apiMock.mockReset();
    showAlertMock.mockReset();
    hasSession.value = false;
    passwordSet.value = true;
    passwordOfferDismissed.value = false;
    storage = makeStorage();
    vi.stubGlobal('localStorage', storage);
  });

  afterEach(() => {
    vi.unstubAllGlobals();
  });

  it('LOGIN-I-001: a login on a device with a password goes to the requested page', async () => {
    answer({ hostname: { hostname: 'wb-mge' }, auth: { auth: true, password_set: true } });
    const { wrapper, router } = await mountLogin();

    await signIn(wrapper);

    expect(router.currentRoute.value.path).toBe('/system');
    expect(hasSession.value).toBe(true);
    expect(passwordSet.value).toBe(true);
  });

  it('LOGIN-I-002: a login answered "no password set" records it and goes on', async () => {
    answer({ hostname: { hostname: 'wb-mge' }, auth: { auth: true, password_set: false } });
    const { wrapper, router } = await mountLogin();

    await signIn(wrapper, 'admin', 'admin');

    expect(hasSession.value).toBe(true);
    expect(passwordSet.value).toBe(false);
    expect(router.currentRoute.value.path).toBe('/system');
  });

  it('LOGIN-I-003: a client that has to wait is told for how long', async () => {
    answer({
      hostname: { hostname: 'wb-mge' },
      auth: { auth: false, error: 'Too many failed login attempts', retry_after: 16 },
    });
    const { wrapper } = await mountLogin();

    await signIn(wrapper, 'admin', 'guess');

    expect(showAlertMock).toHaveBeenCalledWith('Too many failed attempts. Try again in 16 s');
    expect(hasSession.value).toBe(false);
  });

  it('LOGIN-I-004: a device without a password gets the offer', async () => {
    answer({ hostname: { hostname: 'wb-mge' } });
    openWithoutPassword();

    const { wrapper } = await mountLogin();

    expect(wrapper.text()).toContain('Set a username and password');
    expect(wrapper.find('#new-username').exists()).toBe(true);
    expect(wrapper.find('#new-password').exists()).toBe(true);
    expect(wrapper.find('#repeat-password').exists()).toBe(true);
    expect(wrapper.find('.login-decline').text()).toBe('Not now');
    expect(wrapper.find('#username').exists()).toBe(false);
    expect(wrapper.find('#password').exists()).toBe(false);
    expect(wrapper.find('a[href="/logout"]').exists()).toBe(false);
  });

  it('LOGIN-I-005: the credentials are checked before they can be saved', async () => {
    answer({ hostname: { hostname: 'wb-mge' } });
    openWithoutPassword();
    const { wrapper } = await mountLogin();

    expect(saveButton(wrapper).disabled).toBe(true);

    await fillCredentials(wrapper, 'operator', 'short1');
    expect(saveButton(wrapper).disabled).toBe(true);

    await fillCredentials(wrapper, 'operator', 'operator12', 'operator13');
    expect(saveButton(wrapper).disabled).toBe(true);
    expect(wrapper.find('.login-problem').text()).toBe('The passwords do not match');

    await fillCredentials(wrapper, 'oper ator', 'operator12');
    expect(saveButton(wrapper).disabled).toBe(true);
    expect(wrapper.find('.login-problem').text()).toBe('Username: Latin letters, digits, hyphens and underscores');

    await fillCredentials(wrapper, '', 'operator12');
    expect(saveButton(wrapper).disabled).toBe(true);

    await fillCredentials(wrapper, 'operator', 'operator12');
    expect(saveButton(wrapper).disabled).toBe(false);
    expect(wrapper.find('.login-problem').exists()).toBe(false);
  });

  it('LOGIN-I-006: a password equal to the username is refused on the page', async () => {
    answer({ hostname: { hostname: 'wb-mge' } });
    openWithoutPassword();
    const { wrapper } = await mountLogin();

    await fillCredentials(wrapper, 'operator12', 'operator12');

    expect(saveButton(wrapper).disabled).toBe(true);
    expect(wrapper.find('.login-problem').text()).toBe('The password must differ from the username');
  });

  it('LOGIN-I-007: saving posts the credentials and goes on', async () => {
    answer({ hostname: { hostname: 'wb-mge' }, settings: { success: true } });
    openWithoutPassword();
    const { wrapper, router } = await mountLogin();

    await fillCredentials(wrapper, 'operator', 'operator12');
    await wrapper.find('form').trigger('submit');
    await flushPromises();

    expect(apiMock).toHaveBeenCalledWith('settings', {
      method: 'POST',
      json: { login: 'operator', pass: 'operator12' },
    });
    expect(apiMock).not.toHaveBeenCalledWith('auth', expect.anything());
    expect(passwordSet.value).toBe(true);
    expect(router.currentRoute.value.path).toBe('/system');
  });

  it('LOGIN-I-008: a refusal of the device is reported and the offer stays', async () => {
    answer({
      hostname: { hostname: 'wb-mge' },
      settings: () => {
        throw new ApiErrorMock('Password must differ from the login');
      },
    });
    openWithoutPassword();
    const { wrapper, router } = await mountLogin();

    await fillCredentials(wrapper, 'operator', 'operator12');
    await wrapper.find('form').trigger('submit');
    await flushPromises();

    expect(showAlertMock).toHaveBeenCalledWith('The password must differ from the username');
    expect(passwordSet.value).toBe(false);
    expect(router.currentRoute.value.path).toBe('/login');
    expect(wrapper.find('#new-password').exists()).toBe(true);
  });

  it('LOGIN-I-009: "Not now" is kept in this browser and goes on without posting', async () => {
    answer({ hostname: { hostname: 'wb-mge' } });
    openWithoutPassword();
    const { wrapper, router } = await mountLogin();

    await wrapper.find('.login-decline').trigger('click');
    await flushPromises();

    expect(passwordOfferDismissed.value).toBe(true);
    expect(storage.getItem(OFFER_STORAGE_KEY)).toBe('true');
    expect(apiMock).not.toHaveBeenCalledWith('settings', expect.anything());
    expect(router.currentRoute.value.path).toBe('/system');
  });

  it('LOGIN-I-010: once the offer was declined the page shows the sign-in form', async () => {
    answer({ hostname: { hostname: 'wb-mge' } });
    openWithoutPassword();
    passwordOfferDismissed.value = true;

    const { wrapper } = await mountLogin();

    expect(wrapper.find('#username').exists()).toBe(true);
    expect(wrapper.find('#new-username').exists()).toBe(false);
  });
});
