/**
 * Integration tests for Login.vue: the login form, the wait after too many failed attempts and the
 * step that replaces the factory password. The device (api) and the alerts are stubbed.
 *
 * LOGIN-I-001 — a login without the password flag goes straight to the requested page.
 * LOGIN-I-002 — a login with the factory password stays on the page and asks for a new password.
 * LOGIN-I-003 — a refused login that carries retry_after says how long to wait, not "wrong password".
 * LOGIN-I-004 — the new password can only be saved once it is long enough and repeated, and a
 *               repeat that differs is named.
 * LOGIN-I-005 — saving the new password posts it alone to /settings, clears the flag and goes on to
 *               the requested page.
 * LOGIN-I-006 — a refusal of the device is shown in words and keeps the user on the page.
 * LOGIN-I-007 — after a page reload with the flag still set the page opens on the new-password step.
 * LOGIN-I-008 — a new password equal to the username typed at login is refused on the page.
 */

import { describe, it, expect, vi, beforeEach } from 'vitest';
import { mount, flushPromises } from '@vue/test-utils';
import { createI18n } from 'vue-i18n';
import { createRouter, createMemoryHistory } from 'vue-router';
import { messages } from '@/i18n/messages';
import { hasSession, passwordChangeRequired } from '@/common/session';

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

const signIn = async (wrapper: Awaited<ReturnType<typeof mountLogin>>['wrapper'], login = 'admin', pass = 'admin') => {
  await wrapper.find('#username').setValue(login);
  await wrapper.find('#password').setValue(pass);
  await wrapper.find('form').trigger('submit');
  await flushPromises();
};

const fillNewPassword = async (wrapper: Awaited<ReturnType<typeof mountLogin>>['wrapper'], pass: string, repeat = pass) => {
  await wrapper.find('#new-password').setValue(pass);
  await wrapper.find('#repeat-password').setValue(repeat);
};

const saveButton = (wrapper: Awaited<ReturnType<typeof mountLogin>>['wrapper']) =>
  wrapper.find('button[type="submit"]').element as HTMLButtonElement;

describe('Login.vue', () => {
  beforeEach(() => {
    apiMock.mockReset();
    showAlertMock.mockReset();
    hasSession.value = false;
    passwordChangeRequired.value = false;
  });

  it('LOGIN-I-001: a login with a changed password goes to the requested page', async () => {
    answer({ hostname: { hostname: 'wb-mge' }, auth: { auth: true, password_change_required: false } });
    const { wrapper, router } = await mountLogin();

    await signIn(wrapper, 'admin', 'operator12');

    expect(router.currentRoute.value.path).toBe('/system');
    expect(wrapper.find('#new-password').exists()).toBe(false);
  });

  it('LOGIN-I-002: a login with the factory password asks for a new one', async () => {
    answer({ hostname: { hostname: 'wb-mge' }, auth: { auth: true, password_change_required: true } });
    const { wrapper, router } = await mountLogin();

    await signIn(wrapper);

    expect(router.currentRoute.value.path).toBe('/login');
    expect(hasSession.value).toBe(true);
    expect(wrapper.find('#new-password').exists()).toBe(true);
    expect(wrapper.find('#repeat-password').exists()).toBe(true);
    expect(wrapper.find('#password').exists()).toBe(false);
    expect(wrapper.text()).toContain('Set your own password');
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

  it('LOGIN-I-004: the new password is checked before it can be saved', async () => {
    answer({ hostname: { hostname: 'wb-mge' }, auth: { auth: true, password_change_required: true } });
    const { wrapper } = await mountLogin();
    await signIn(wrapper);

    await fillNewPassword(wrapper, 'short1');
    expect(saveButton(wrapper).disabled).toBe(true);

    await fillNewPassword(wrapper, 'operator12', 'operator13');
    expect(saveButton(wrapper).disabled).toBe(true);
    expect(wrapper.find('.login-problem').text()).toBe('The passwords do not match');

    await fillNewPassword(wrapper, 'operator12');
    expect(saveButton(wrapper).disabled).toBe(false);
    expect(wrapper.find('.login-problem').exists()).toBe(false);
  });

  it('LOGIN-I-008: a new password equal to the username is refused on the page', async () => {
    answer({ hostname: { hostname: 'wb-mge' }, auth: { auth: true, password_change_required: true } });
    const { wrapper } = await mountLogin();
    await signIn(wrapper, 'operator12', 'admin');

    await fillNewPassword(wrapper, 'operator12');

    expect(saveButton(wrapper).disabled).toBe(true);
    expect(wrapper.find('.login-problem').text()).toBe('The password must differ from the username');
  });

  it('LOGIN-I-005: saving the new password posts it and goes on', async () => {
    answer({
      hostname: { hostname: 'wb-mge' },
      auth: { auth: true, password_change_required: true },
      settings: { success: true },
    });
    const { wrapper, router } = await mountLogin();
    await signIn(wrapper);

    await fillNewPassword(wrapper, 'operator12');
    await wrapper.find('form').trigger('submit');
    await flushPromises();

    expect(apiMock).toHaveBeenCalledWith('settings', { method: 'POST', json: { pass: 'operator12' } });
    expect(passwordChangeRequired.value).toBe(false);
    expect(router.currentRoute.value.path).toBe('/system');
  });

  it('LOGIN-I-006: a refusal of the device is reported and the step stays', async () => {
    answer({
      hostname: { hostname: 'wb-mge' },
      auth: { auth: true, password_change_required: true },
      settings: () => {
        throw new ApiErrorMock('Password must differ from the login');
      },
    });
    const { wrapper, router } = await mountLogin();
    await signIn(wrapper);

    await fillNewPassword(wrapper, 'operator12');
    await wrapper.find('form').trigger('submit');
    await flushPromises();

    expect(showAlertMock).toHaveBeenCalledWith('The password must differ from the username');
    expect(passwordChangeRequired.value).toBe(true);
    expect(router.currentRoute.value.path).toBe('/login');
    expect(wrapper.find('#new-password').exists()).toBe(true);
  });

  it('LOGIN-I-007: a reload with the flag still set opens on the new-password step', async () => {
    answer({ hostname: { hostname: 'wb-mge' } });
    hasSession.value = true;
    passwordChangeRequired.value = true;

    const { wrapper } = await mountLogin();

    expect(wrapper.find('#new-password').exists()).toBe(true);
    expect(wrapper.find('a[href="/logout"]').exists()).toBe(true);
  });
});
