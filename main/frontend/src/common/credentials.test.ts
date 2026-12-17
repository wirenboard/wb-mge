/**
 * Unit tests for credentials.ts - the login and password rules shared by the login page, the
 * System page and the settings file import.
 *
 * CRED-U-001 - a login of letters, digits, "_" and "-" up to 31 characters is valid, others are not.
 * CRED-U-002 - a new password of 8 to 31 printable ASCII characters is taken.
 * CRED-U-003 - a new password equal to the login is refused, as the firmware refuses it.
 */

import { describe, it, expect } from 'vitest';
import { isAcceptableNewPassword, isValidLogin } from '@/common/credentials';

describe('credentials', () => {
  it('CRED-U-001: a login of letters, digits, "_" and "-" up to 31 characters', () => {
    expect(isValidLogin('operator_1-a')).toBe(true);
    expect(isValidLogin('a'.repeat(31))).toBe(true);
    expect(isValidLogin('a'.repeat(32))).toBe(false);
    expect(isValidLogin('')).toBe(false);
    expect(isValidLogin('op erator')).toBe(false);
    expect(isValidLogin('оператор')).toBe(false);
  });

  it('CRED-U-002: a new password of 8 to 31 printable ASCII characters', () => {
    expect(isAcceptableNewPassword('secret 1~', 'admin')).toBe(true);
    expect(isAcceptableNewPassword('a'.repeat(31), 'admin')).toBe(true);
    expect(isAcceptableNewPassword('a'.repeat(32), 'admin')).toBe(false);
    expect(isAcceptableNewPassword('short', 'admin')).toBe(false);
    expect(isAcceptableNewPassword('пароль12', 'admin')).toBe(false);
    expect(isAcceptableNewPassword('tab\there1', 'admin')).toBe(false);
  });

  it('CRED-U-003: a new password equal to the login is refused', () => {
    expect(isAcceptableNewPassword('operator12', 'operator12')).toBe(false);
  });
});
