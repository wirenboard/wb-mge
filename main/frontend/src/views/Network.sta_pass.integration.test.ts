/**
 * Integration tests for Network.vue — the Wi-Fi network key the device never sends back.
 *
 * NW-I-010 — with a key stored for the same network the field is empty, optional and says the key
 *            is set; saving leaves sta_pass out of the request, so the stored key is kept.
 * NW-I-011 — a typed key is sent.
 * NW-I-012 — with no key stored the field is required.
 * NW-I-014 — another network or another kind of security keeps the stored key, as before the key
 *            stopped coming back: the field stays optional and saving leaves sta_pass out.
 * NW-I-013 — an open network sends an empty key.
 */

import { describe, it, expect, vi, beforeEach } from 'vitest';
import { mount, flushPromises } from '@vue/test-utils';
import { ref, shallowRef } from 'vue';
import { createI18n } from 'vue-i18n';
import { createRouter, createMemoryHistory, matchedRouteKey } from 'vue-router';
import { messages } from '@/i18n/messages';

vi.mock('@/common/network', () => ({
  useWifi: () => ({
    wifi: ref([]),
    isPolling: ref(false),
    startPolling: vi.fn(),
    stopPolling: vi.fn(),
  }),
}));

vi.mock('@/common/settings', () => ({
  useSettings: vi.fn(),
}));

vi.mock('@/utils/api', () => ({
  api: vi.fn().mockResolvedValue({}),
}));

vi.mock('@/utils/validation', () => ({
  onCustomValidation: vi.fn(),
}));

vi.mock('@unhead/vue', () => ({
  injectHead: () => ({}),
  useHead: vi.fn(),
  createUnhead: vi.fn(() => ({})),
  headSymbol: Symbol('head'),
}));

const i18n = createI18n({ legacy: false, locale: 'en', messages, missingWarn: false, fallbackWarn: false });

const makeWifi = (overrides: Record<string, unknown> = {}) => ({
  mode: 'sta',
  ap_ssid: 'TestAP',
  ap_pass_set: true,
  ap_pass_source: 'efuse',
  ap_auth: 'wpa2_psk',
  ap_ip_static: '192.168.5.1',
  ap_mask_static: '255.255.255.0',
  ap_gw_static: '192.168.5.1',
  sta_ssid: 'Office',
  sta_auth: 'wpa2_psk',
  sta_pass_set: true,
  sta_dhcpc: true,
  sta_ip_static: '192.168.1.7',
  sta_mask_static: '255.255.255.0',
  sta_gw_static: '192.168.1.1',
  ...overrides,
});

const makeSettings = (wifi: ReturnType<typeof makeWifi>) => ({
  wifi_perm_disable: false,
  wifi,
  ethernet: { dhcpc: true, ip_static: '192.168.0.7', mask_static: '255.255.255.0', gw_static: '192.168.0.1' },
});

const updateSettingsMock = vi.fn();

const mountNetwork = async (stored: ReturnType<typeof makeWifi>) => {
  const { useSettings } = await import('@/common/settings');
  vi.mocked(useSettings).mockReturnValue({
    data: ref(JSON.parse(JSON.stringify(makeSettings(stored)))),
    initData: ref(JSON.parse(JSON.stringify(makeSettings(stored)))),
    isChanged: () => false,
    isLoading: ref(false),
    updateSettings: updateSettingsMock,
  } as never);

  const { default: Network } = await import('@/views/Network.vue');
  const router = createRouter({
    history: createMemoryHistory(),
    routes: [
      { path: '/', component: { template: '<div/>' } },
      { path: '/logout', component: { template: '<div/>' } },
      { path: '/network', component: { template: '<div/>' } },
    ],
  });
  await router.push('/network');
  await router.isReady();
  const wrapper = mount(Network, {
    global: {
      plugins: [i18n, router],
      provide: { [matchedRouteKey as symbol]: shallowRef({ leaveGuards: new Set(), updateGuards: new Set() }) },
    },
  });
  await flushPromises();
  return wrapper;
};

const staPass = (wrapper: Awaited<ReturnType<typeof mountNetwork>>) =>
  wrapper.find('#sta_pass').element as HTMLInputElement;

const saveWifi = async (wrapper: Awaited<ReturnType<typeof mountNetwork>>) => {
  await wrapper.find('#sta_pass').element.closest('form')!.dispatchEvent(new Event('submit'));
  await flushPromises();
  return updateSettingsMock.mock.calls.at(-1)![0].wifi;
};

describe('Network.vue — the Wi-Fi network key', () => {
  beforeEach(() => {
    updateSettingsMock.mockReset();
  });

  it('NW-I-010: a stored key of the same network is kept when the field is left empty', async () => {
    const wrapper = await mountNetwork(makeWifi());

    expect(staPass(wrapper).value).toBe('');
    expect(staPass(wrapper).required).toBe(false);
    expect(staPass(wrapper).placeholder).toBe('Type to change');

    const sent = await saveWifi(wrapper);
    expect(sent.sta_ssid).toBe('Office');
    expect(sent).not.toHaveProperty('sta_pass');

    wrapper.unmount();
  });

  it('NW-I-011: a typed key is sent', async () => {
    const wrapper = await mountNetwork(makeWifi());

    await wrapper.find('#sta_pass').setValue('new-office-key');
    const sent = await saveWifi(wrapper);
    expect(sent.sta_pass).toBe('new-office-key');

    wrapper.unmount();
  });

  it('NW-I-012: no stored key makes the key required', async () => {
    const wrapper = await mountNetwork(makeWifi({ sta_pass_set: false }));
    expect(staPass(wrapper).required).toBe(true);
    expect(staPass(wrapper).placeholder).toBe('Enter password');

    wrapper.unmount();
  });

  it('NW-I-014: another network or another kind of security keeps the stored key', async () => {
    const wrapper = await mountNetwork(makeWifi());
    const { useSettings } = await import('@/common/settings');
    const { data } = vi.mocked(useSettings).mock.results.at(-1)!.value;
    data.value.wifi.sta_ssid = 'Warehouse';
    data.value.wifi.sta_auth = 'wpa3_psk';
    await flushPromises();
    expect(staPass(wrapper).required).toBe(false);
    expect(staPass(wrapper).placeholder).toBe('Type to change');

    const sent = await saveWifi(wrapper);
    expect(sent.sta_ssid).toBe('Warehouse');
    expect(sent.sta_auth).toBe('wpa3_psk');
    expect(sent).not.toHaveProperty('sta_pass');

    wrapper.unmount();
  });

  it('NW-I-013: an open network sends an empty key', async () => {
    const wrapper = await mountNetwork(makeWifi({ sta_auth: 'open', sta_pass_set: false }));

    wrapper.find('#sta_auth').element.closest('form')!.dispatchEvent(new Event('submit'));
    await flushPromises();
    expect(updateSettingsMock.mock.calls.at(-1)![0].wifi.sta_pass).toBe('');

    wrapper.unmount();
  });
});
