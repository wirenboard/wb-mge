/**
 * Unit tests for deviceAddress.ts - where a page goes once the device has taken a new hostname.
 *
 * ADDR-U-001 - a page opened as <old>.local moves to <new>.local, keeping the port and the path.
 * ADDR-U-002 - a page opened by the bare old name moves to the bare new name.
 * ADDR-U-003 - the old name is matched whatever its case.
 * ADDR-U-004 - a page opened by an IP address or another name stays.
 * ADDR-U-005 - a name that did not change moves nothing.
 */

import { describe, it, expect } from 'vitest';
import { addressAfterRename } from '@/utils/deviceAddress';

describe('addressAfterRename', () => {
  it('ADDR-U-001: <old>.local moves to <new>.local with the port and the path', () => {
    expect(addressAfterRename('http://wb-mge.local:8080/system?x=1', 'wb-mge', 'mge-hall'))
      .toBe('http://mge-hall.local:8080/system?x=1');
  });

  it('ADDR-U-002: the bare old name moves to the bare new name', () => {
    expect(addressAfterRename('http://wb-mge/system', 'wb-mge', 'mge-hall')).toBe('http://mge-hall/system');
  });

  it('ADDR-U-003: the old name is matched whatever its case', () => {
    expect(addressAfterRename('http://wb-mge.local/', 'WB-MGE', 'mge-hall')).toBe('http://mge-hall.local/');
  });

  it('ADDR-U-004: an IP address or another name stays', () => {
    expect(addressAfterRename('http://192.168.0.7/system', 'wb-mge', 'mge-hall')).toBeNull();
    expect(addressAfterRename('http://mge.lab.example/system', 'wb-mge', 'mge-hall')).toBeNull();
    expect(addressAfterRename('http://wb-mge.lab.example/system', 'wb-mge', 'mge-hall')).toBeNull();
  });

  it('ADDR-U-005: a name that did not change moves nothing', () => {
    expect(addressAfterRename('http://wb-mge.local/', 'wb-mge', 'WB-MGE')).toBeNull();
    expect(addressAfterRename('http://wb-mge.local/', '', 'mge-hall')).toBeNull();
  });
});
