import { describe, expect, it } from 'vitest';
import { slavicPluralization } from '@/i18n/slavicPluralization';

const FORMS = ['zero', 'one', 'few', 'many'];

describe('slavicPluralization', () => {
  it.each([
    [0, 'zero'], [1, 'one'], [2, 'few'], [4, 'few'], [5, 'many'], [11, 'many'], [12, 'many'],
    [21, 'one'], [22, 'few'], [111, 'many'], [112, 'many'], [121, 'one'],
  ])('%i takes the form "%s"', (n, form) => {
    expect(FORMS[slavicPluralization(n, FORMS.length)]).toBe(form);
  });
});
