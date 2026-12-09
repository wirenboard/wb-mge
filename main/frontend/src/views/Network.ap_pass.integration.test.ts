/**
 * Integration tests for Network.vue — the access point key the device never sends back.
 *
 * NW-I-014 — with a key stored the field is empty and optional; saving leaves ap_pass out of the
 *            request, so the stored key is kept.
 * NW-I-015 — a typed key is sent.
 * NW-I-016 — no key stored (the access point was open) makes the field required.
 * NW-I-017 — the eFuse key is pointed to on the device label, the one derived from the MAC is warned
 *            about, a key of the user's gets neither.
 * NW-I-018 — an open access point sends an empty key.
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
  mode: 'ap',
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

const apPass = (wrapper: Awaited<ReturnType<typeof mountNetwork>>) =>
  wrapper.find('#ap_pass').element as HTMLInputElement;

const saveWifi = async (wrapper: Awaited<ReturnType<typeof mountNetwork>>) => {
  await wrapper.find('#ap_auth').element.closest('form')!.dispatchEvent(new Event('submit'));
  await flushPromises();
  return updateSettingsMock.mock.calls.at(-1)![0].wifi;
};

const FACTORY_HINT = 'The factory password printed on the device label';
const MAC_HINT = 'The factory password derived from the MAC address is easy to work out';

describe('Network.vue — the access point key', () => {
  beforeEach(() => {
    updateSettingsMock.mockReset();
  });

  it('NW-I-014: a stored key is kept when the field is left empty', async () => {
    const wrapper = await mountNetwork(makeWifi());

    expect(apPass(wrapper).value).toBe('');
    expect(apPass(wrapper).required).toBe(false);
    expect(apPass(wrapper).placeholder).toBe('Set; leave empty to keep it');

    const sent = await saveWifi(wrapper);
    expect(sent.ap_ssid).toBe('TestAP');
    expect(sent).not.toHaveProperty('ap_pass');

    wrapper.unmount();
  });

  it('NW-I-015: a typed key is sent', async () => {
    const wrapper = await mountNetwork(makeWifi());

    await wrapper.find('#ap_pass').setValue('new-ap-key');
    const sent = await saveWifi(wrapper);
    expect(sent.ap_pass).toBe('new-ap-key');

    wrapper.unmount();
  });

  it('NW-I-016: no stored key makes the key required', async () => {
    const wrapper = await mountNetwork(makeWifi({ ap_pass_set: false, ap_pass_source: 'user' }));

    expect(apPass(wrapper).required).toBe(true);
    expect(apPass(wrapper).placeholder).toBe('Enter password');

    wrapper.unmount();
  });

  it('NW-I-017: the eFuse key is pointed to on the label, the MAC one is warned about', async () => {
    for (const [source, hint] of [['efuse', FACTORY_HINT], ['mac', MAC_HINT]]) {
      const wrapper = await mountNetwork(makeWifi({ ap_pass_source: source }));
      expect(wrapper.text()).toContain(hint);

      await wrapper.find('#ap_pass').setValue('new-ap-key');
      expect(wrapper.text()).not.toContain(hint);
      wrapper.unmount();
    }

    const own = await mountNetwork(makeWifi({ ap_pass_source: 'user' }));
    expect(own.text()).not.toContain(FACTORY_HINT);
    expect(own.text()).not.toContain(MAC_HINT);
    own.unmount();
  });

  it('NW-I-018: an open access point sends an empty key', async () => {
    const wrapper = await mountNetwork(makeWifi({ ap_auth: 'open' }));

    const sent = await saveWifi(wrapper);
    expect(sent.ap_pass).toBe('');

    wrapper.unmount();
  });
});
