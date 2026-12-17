/**
 * Integration tests for Configuration.vue - loading a settings file with passwords in it.
 *
 * CFG-I-001 - a file without passwords is sent at once and asks for nothing.
 * CFG-I-002 - a file of an older firmware asks for the current password, then sends the Wi-Fi
 *             network key and the web interface password with it, but not the access point password.
 * CFG-I-003 - a web interface password the device would refuse is not sent, and the user is told.
 * CFG-I-004 - cancelling the current password sends nothing.
 * CFG-I-005 - a refused current password keeps the file loaded for another try.
 * CFG-I-006 - a device without a password loads the file at once, and its password is set from then on.
 * CFG-I-007 - a file the device took but could not read back counts as loaded.
 * CFG-I-008 - a file the device refused leaves the device without a password.
 * CFG-I-009 - a file with another hostname moves a page opened by the old name to the new one, once
 *             the device took it: the re-read then fails with 421, as the old name is not the
 *             device's any more. A refused file moves nothing.
 */

import { describe, it, expect, vi, beforeEach } from 'vitest';
import { mount, flushPromises } from '@vue/test-utils';
import { ref } from 'vue';
import { createI18n } from 'vue-i18n';
import { messages } from '@/i18n/messages';

import { passwordSet } from '@/common/session';

const updateSettingsMock = vi.fn();
const showAlertMock = vi.fn();

const { SettingsRefreshErrorMock } = vi.hoisted(() => ({
  SettingsRefreshErrorMock: class SettingsRefreshError extends Error {},
}));

vi.mock('@/common/settings', () => ({
  SettingsRefreshError: SettingsRefreshErrorMock,
  useSettings: () => ({
    data: ref({ login: 'admin' }),
    initData: ref({ hostname: 'wb-mge', login: 'admin' }),
    updateSettings: updateSettingsMock,
  }),
}));

vi.mock('@/common/alert', () => ({
  useAlerts: () => ({ showAlert: showAlertMock }),
}));

const i18n = createI18n({ legacy: false, locale: 'en', fallbackLocale: 'en', messages });

const olderFile = {
  hostname: 'mge',
  login: 'admin',
  pass: 'integrator-1',
  web_port: 80,
  wifi: { mode: 'sta', ap_ssid: 'WB-MGE', ap_pass: 'x1y2z3w4', sta_ssid: 'Office', sta_pass: 'office-key' },
};

const mountConfiguration = async () => {
  const { default: Configuration } = await import('@/components/Configuration.vue');
  return mount(Configuration, { props: { cmd: vi.fn() }, global: { plugins: [i18n] } });
};

const loadFile = async (wrapper: Awaited<ReturnType<typeof mountConfiguration>>, content: unknown) => {
  const input = wrapper.find('input[type="file"]');
  const file = new File([JSON.stringify(content)], 'settings.json', { type: 'application/json' });
  Object.defineProperty(input.element, 'files', { value: [file], configurable: true });
  // Calls left by an earlier load in the same test must not end the wait before this file is read.
  const callsBefore = updateSettingsMock.mock.calls.length;
  await input.trigger('change');
  await vi.waitFor(() => {
    const newCalls = updateSettingsMock.mock.calls.length - callsBefore;
    expect(newCalls + wrapper.findAll('#import-current-password').length).toBeGreaterThan(0);
  });
  await flushPromises();
};

describe('Configuration.vue - loading a settings file', () => {
  beforeEach(() => {
    updateSettingsMock.mockReset();
    showAlertMock.mockReset();
    passwordSet.value = true;
  });

  it('CFG-I-001: a file without passwords is sent at once', async () => {
    const wrapper = await mountConfiguration();

    await loadFile(wrapper, { hostname: 'mge', login: 'admin', wifi: { mode: 'sta', ap_pass_source: 'efuse' } });

    expect(wrapper.find('#import-current-password').exists()).toBe(false);
    expect(updateSettingsMock).toHaveBeenCalledWith({ hostname: 'mge', login: 'admin', wifi: { mode: 'sta', ap_pass_source: 'efuse' } });

    wrapper.unmount();
  });

  it('CFG-I-002: an older file asks for the current password and sends the passwords it may', async () => {
    const wrapper = await mountConfiguration();

    await loadFile(wrapper, olderFile);
    expect(updateSettingsMock).not.toHaveBeenCalled();
    expect(wrapper.text()).toContain('Current password');

    await wrapper.find('#import-current-password').setValue('device-pass-1');
    await wrapper.find('form.configuration-currentPass').trigger('submit');
    await flushPromises();

    const sent = updateSettingsMock.mock.calls.at(-1)![0];
    expect(sent.current_pass).toBe('device-pass-1');
    expect(sent.pass).toBe('integrator-1');
    expect(sent.wifi.sta_pass).toBe('office-key');
    expect(sent.wifi).not.toHaveProperty('ap_pass');
    expect(wrapper.find('#import-current-password').exists()).toBe(false);

    wrapper.unmount();
  });

  it('CFG-I-003: a web password the device would refuse is not sent, and the user is told', async () => {
    const wrapper = await mountConfiguration();

    await loadFile(wrapper, { ...olderFile, pass: 'admin' });

    expect(wrapper.find('#import-current-password').exists()).toBe(false);
    expect(updateSettingsMock.mock.calls.at(-1)![0]).not.toHaveProperty('pass');
    expect(showAlertMock).toHaveBeenCalledWith('import_pass_skipped', expect.objectContaining({ type: 'warning' }));

    wrapper.unmount();
  });

  it('CFG-I-004: cancelling the current password sends nothing', async () => {
    const wrapper = await mountConfiguration();

    await loadFile(wrapper, olderFile);
    await wrapper.find('[data-test="import-cancel"]').trigger('click');

    expect(wrapper.find('#import-current-password').exists()).toBe(false);
    expect(updateSettingsMock).not.toHaveBeenCalled();

    wrapper.unmount();
  });

  it('CFG-I-005: a refused current password keeps the file for another try', async () => {
    const wrapper = await mountConfiguration();
    updateSettingsMock.mockRejectedValueOnce(new Error('Current password is wrong'));

    await loadFile(wrapper, olderFile);
    await wrapper.find('#import-current-password').setValue('wrong-pass');
    await wrapper.find('form.configuration-currentPass').trigger('submit');
    await flushPromises();

    expect(wrapper.find('#import-current-password').exists()).toBe(true);
    expect(updateSettingsMock).toHaveBeenCalledTimes(1);

    wrapper.unmount();
  });

  it('CFG-I-006: a device without a password loads the file at once and has a password after it', async () => {
    passwordSet.value = false;
    const wrapper = await mountConfiguration();

    await loadFile(wrapper, olderFile);

    expect(wrapper.find('#import-current-password').exists()).toBe(false);
    const sent = updateSettingsMock.mock.calls.at(-1)![0];
    expect(sent.pass).toBe('integrator-1');
    expect(sent).not.toHaveProperty('current_pass');
    expect(passwordSet.value).toBe(true);

    wrapper.unmount();
  });

  it('CFG-I-007: a file the device took but could not read back counts as loaded', async () => {
    passwordSet.value = false;
    updateSettingsMock.mockRejectedValueOnce(new SettingsRefreshErrorMock('connection_error'));
    const wrapper = await mountConfiguration();

    await loadFile(wrapper, olderFile);

    expect(passwordSet.value).toBe(true);

    wrapper.unmount();
  });

  it('CFG-I-008: a file the device refused leaves the device without a password', async () => {
    passwordSet.value = false;
    updateSettingsMock.mockRejectedValueOnce(new Error('Invalid settings'));
    const wrapper = await mountConfiguration();

    await loadFile(wrapper, olderFile);

    expect(passwordSet.value).toBe(false);

    wrapper.unmount();
  });

  it('CFG-I-009: a file that renames the device moves a page opened by the old name', async () => {
    const assign = vi.fn();
    vi.stubGlobal('location', { href: 'http://wb-mge.local/system', assign });
    const renaming = { hostname: 'mge-hall', login: 'admin', wifi: { mode: 'sta', ap_pass_source: 'efuse' } };

    updateSettingsMock.mockRejectedValueOnce(new SettingsRefreshErrorMock('connection_error'));
    const wrapper = await mountConfiguration();
    await loadFile(wrapper, renaming);
    expect(assign).toHaveBeenCalledWith('http://mge-hall.local/system');
    wrapper.unmount();

    assign.mockClear();
    updateSettingsMock.mockRejectedValueOnce(new Error('Invalid hostname'));
    const refused = await mountConfiguration();
    await loadFile(refused, renaming);
    expect(assign).not.toHaveBeenCalled();
    refused.unmount();

    vi.unstubAllGlobals();
  });
});
