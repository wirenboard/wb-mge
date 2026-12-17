/**
 * Integration tests for Network.vue - the Wi-Fi keys the device never sends back: that of the
 * network it joins and that of its own access point.
 *
 * NW-I-010 - with a key stored for the same network the field is empty, optional and says the key
 *            is set; saving leaves sta_pass out of the request, so the stored key is kept.
 * NW-I-011 - a typed key is sent.
 * NW-I-012 - with no key stored the field is required.
 * NW-I-013 - an open network sends an empty key.
 * NW-I-019 - another network or another kind of security keeps the stored key, as before the key
 *            stopped coming back: the field stays optional and saving leaves sta_pass out.
 * NW-I-014 - with an access point key stored the field is empty and optional; saving leaves ap_pass
 *            out of the request, so the stored key is kept.
 * NW-I-015 - a typed access point key is sent.
 * NW-I-016 - no access point key stored (the access point was open) makes the field required.
 * NW-I-017 - the access point key derived from the MAC is warned about until another one is typed;
 *            the eFuse key and a key of the user's are not.
 * NW-I-018 - an open access point sends an empty key.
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

// The Wi-Fi settings as GET /settings gives them; mode decides which of the two cards is shown.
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

type NetworkWrapper = Awaited<ReturnType<typeof mountNetwork>>;

const staPass = (wrapper: NetworkWrapper) => wrapper.find('#sta_pass').element as HTMLInputElement;
const apPass = (wrapper: NetworkWrapper) => wrapper.find('#ap_pass').element as HTMLInputElement;

// Submits the form of the given field and returns the wifi part of the request it sent.
const saveWifi = async (wrapper: NetworkWrapper, field = '#sta_pass') => {
  await wrapper.find(field).element.closest('form')!.dispatchEvent(new Event('submit'));
  await flushPromises();
  return updateSettingsMock.mock.calls.at(-1)![0].wifi;
};

const makeApWifi = (overrides: Record<string, unknown> = {}) => makeWifi({ mode: 'ap', ...overrides });
const saveApWifi = (wrapper: NetworkWrapper) => saveWifi(wrapper, '#ap_auth');

describe('Network.vue - the Wi-Fi network key', () => {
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

  it('NW-I-019: another network or another kind of security keeps the stored key', async () => {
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

const MAC_HINT = 'The factory password derived from the MAC address is easy to work out';

describe('Network.vue - the access point key', () => {
  beforeEach(() => {
    updateSettingsMock.mockReset();
  });

  it('NW-I-014: a stored key is kept when the field is left empty', async () => {
    const wrapper = await mountNetwork(makeApWifi());

    expect(apPass(wrapper).value).toBe('');
    expect(apPass(wrapper).required).toBe(false);
    expect(apPass(wrapper).placeholder).toBe('Type to change');

    const sent = await saveApWifi(wrapper);
    expect(sent.ap_ssid).toBe('TestAP');
    expect(sent).not.toHaveProperty('ap_pass');

    wrapper.unmount();
  });

  it('NW-I-015: a typed key is sent', async () => {
    const wrapper = await mountNetwork(makeApWifi());

    await wrapper.find('#ap_pass').setValue('new-ap-key');
    const sent = await saveApWifi(wrapper);
    expect(sent.ap_pass).toBe('new-ap-key');

    wrapper.unmount();
  });

  it('NW-I-016: no stored key makes the key required', async () => {
    const wrapper = await mountNetwork(makeApWifi({ ap_pass_set: false, ap_pass_source: 'user' }));

    expect(apPass(wrapper).required).toBe(true);
    expect(apPass(wrapper).placeholder).toBe('Enter password');

    wrapper.unmount();
  });

  it('NW-I-017: the key derived from the MAC is warned about', async () => {
    const wrapper = await mountNetwork(makeApWifi({ ap_pass_source: 'mac' }));
    expect(wrapper.text()).toContain(MAC_HINT);

    await wrapper.find('#ap_pass').setValue('new-ap-key');
    expect(wrapper.text()).not.toContain(MAC_HINT);
    wrapper.unmount();

    for (const source of ['efuse', 'user']) {
      const other = await mountNetwork(makeApWifi({ ap_pass_source: source }));
      expect(other.text()).not.toContain(MAC_HINT);
      other.unmount();
    }
  });

  it('NW-I-018: an open access point sends an empty key', async () => {
    const wrapper = await mountNetwork(makeApWifi({ ap_auth: 'open' }));

    const sent = await saveApWifi(wrapper);
    expect(sent.ap_pass).toBe('');

    wrapper.unmount();
  });
});
