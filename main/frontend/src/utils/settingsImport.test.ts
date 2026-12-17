/**
 * Unit tests for settingsImport.ts - which passwords a settings file loads.
 *
 * IMP-U-001 - a file of this firmware without passwords loads as it is and needs no current password.
 * IMP-U-002 - a file of an older firmware loads its Wi-Fi network key and its web interface password,
 *             the latter with the current password; its access point password is left out.
 * IMP-U-003 - an access point password written by hand into a file of this firmware is loaded.
 * IMP-U-004 - a web interface password the firmware would refuse is left out and reported, and the
 *             file then needs no current password for it.
 * IMP-U-005 - another login needs the current password even without a password in the file.
 * IMP-U-006 - a current password left in the file is never sent as it is.
 * IMP-U-007 - a device without a password needs no current password, whatever the file changes.
 */

import { describe, it, expect } from 'vitest';
import type { Settings } from '@/common/types';
import { prepareSettingsImport } from '@/utils/settingsImport';

const CURRENT_LOGIN = 'admin';

// A file as this firmware saves it: no passwords, the *_pass_set flags and ap_pass_source instead.
const currentFile = (): Settings => ({
  hostname: 'mge',
  login: 'admin',
  web_port: 80,
  io_bus: false,
  vout: false,
  cache_modbus_port: 503,
  cache_modbus_server_enabled: false,
  cache_value_timeout_s: 60,
  update_channel: 'stable',
  wifi: {
    mode: 'sta',
    ap_ip_static: '192.168.5.1',
    ap_mask_static: '255.255.255.0',
    ap_gw_static: '192.168.5.1',
    ap_ssid: 'WB-MGE',
    ap_auth: 'wpa2_psk',
    ap_pass_set: true,
    ap_pass_source: 'efuse',
    sta_ssid: 'Office',
    sta_auth: 'wpa2_psk',
    sta_pass_set: true,
    sta_dhcpc: true,
    sta_ip_static: '192.168.1.7',
    sta_gw_static: '192.168.1.1',
    sta_mask_static: '255.255.255.0',
  },
});

// A file as an older firmware saved it: every password in plain text, no flags.
const olderFile = (): Settings => {
  const file = currentFile();
  const wifi = { ...file.wifi!, ap_pass: 'x1y2z3w4', sta_pass: 'office-key' };
  delete wifi.ap_pass_set;
  delete wifi.ap_pass_source;
  delete wifi.sta_pass_set;
  return { ...file, pass: 'integrator-1', wifi };
};

describe('prepareSettingsImport', () => {
  it('IMP-U-001: a file without passwords loads as it is', () => {
    const prepared = prepareSettingsImport(currentFile(), CURRENT_LOGIN, true);

    expect(prepared.settings).toEqual(currentFile());
    expect(prepared.needsCurrentPass).toBe(false);
    expect(prepared.passSkipped).toBe(false);
  });

  it('IMP-U-002: an older file loads the network key and the web password, not the access point one', () => {
    const prepared = prepareSettingsImport(olderFile(), CURRENT_LOGIN, true);

    expect(prepared.settings.wifi?.sta_pass).toBe('office-key');
    expect(prepared.settings.pass).toBe('integrator-1');
    expect(prepared.settings.wifi).not.toHaveProperty('ap_pass');
    expect(prepared.needsCurrentPass).toBe(true);
    expect(prepared.passSkipped).toBe(false);
  });

  it('IMP-U-003: an access point password written into a file of this firmware is loaded', () => {
    const file = currentFile();
    file.wifi!.ap_pass = 'site-ap-key';

    const prepared = prepareSettingsImport(file, CURRENT_LOGIN, true);

    expect(prepared.settings.wifi?.ap_pass).toBe('site-ap-key');
    expect(prepared.needsCurrentPass).toBe(false);
  });

  it('IMP-U-004: a web password the firmware would refuse is left out and reported', () => {
    for (const pass of ['admin', 'short', 'a'.repeat(32), 'пароль-длинный', CURRENT_LOGIN.padEnd(8, '1')]) {
      const file = olderFile();
      file.pass = pass;
      file.login = pass === CURRENT_LOGIN.padEnd(8, '1') ? pass : CURRENT_LOGIN;

      const prepared = prepareSettingsImport(file, CURRENT_LOGIN, true);

      expect(prepared.settings, pass).not.toHaveProperty('pass');
      expect(prepared.passSkipped, pass).toBe(true);
    }

    const prepared = prepareSettingsImport({ ...olderFile(), pass: 'admin' }, CURRENT_LOGIN, true);
    expect(prepared.needsCurrentPass).toBe(false);
  });

  it('IMP-U-005: another login needs the current password', () => {
    const prepared = prepareSettingsImport({ ...currentFile(), login: 'operator' }, CURRENT_LOGIN, true);

    expect(prepared.settings.login).toBe('operator');
    expect(prepared.needsCurrentPass).toBe(true);
  });

  it('IMP-U-006: a current password left in the file is not sent', () => {
    const prepared = prepareSettingsImport({ ...currentFile(), current_pass: 'stale' }, CURRENT_LOGIN, true);

    expect(prepared.settings).not.toHaveProperty('current_pass');
  });

  it('IMP-U-007: a device without a password needs no current password', () => {
    const prepared = prepareSettingsImport({ ...olderFile(), login: 'operator' }, CURRENT_LOGIN, false);

    expect(prepared.settings.pass).toBe('integrator-1');
    expect(prepared.settings.login).toBe('operator');
    expect(prepared.needsCurrentPass).toBe(false);
  });
});
