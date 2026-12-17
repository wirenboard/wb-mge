import { computed, ref, watch } from 'vue';
import { forgetPasswordOfferDismissal, passwordOfferDismissed } from '@/common/passwordOffer';
import type { Session } from '@/common/types';
import { api } from '@/utils/api';

export const hasSession = ref(false);

// False while the device has no password: everything is open without a login, and the login page
// offers to set one instead of asking for it.
export const passwordSet = ref(true);

// The device has no password, and the user has neither set one nor declined to on this browser:
// the login page offers to set one, and every other page leads there.
export const passwordOfferPending = computed(() =>
  hasSession.value && (!passwordSet.value) && (!passwordOfferDismissed.value));

// The device let this browser in (a login, or a /session answer), saying whether it has a password.
export const markSignedIn = (passwordIsSet: boolean) => {
  passwordSet.value = passwordIsSet;
  if (passwordIsSet) {
    forgetPasswordOfferDismissal();
  }
  hasSession.value = true;
};

// The device took a first or a new password. Had it none, it has answered with a session for this
// browser. Like seeing the device with a password at sign-in, this forgets "Not now", so after a
// factory reset the offer comes back.
export const markPasswordSet = () => {
  passwordSet.value = true;
  forgetPasswordOfferDismissal();
};

// Cached in-flight/result of the /session probe. Reused so the cold-load guard
// chain (`/` -> redirect -> `/login`) does ONE request instead of two.
let probe: Promise<boolean> | null = null;

// Invalidate the cached probe whenever auth is cleared (a 401 in api() or logout
// flips hasSession to false), so the next guard genuinely re-checks the server
// instead of returning a stale result. Sync flush is required: with the default
// (pre) flush the reset is async, leaving a window where an expired session
// (api() just set hasSession=false) could still let a stale resolved-true probe
// pass a route guard. Sync flush nulls the probe in the same tick.
watch(hasSession, (authed) => {
  if (!authed) {
    probe = null;
    passwordSet.value = true;
  }
}, { flush: 'sync' });

export const useSession = async (): Promise<boolean> => {
  if (hasSession.value) return true;
  if (!probe) {
    probe = api<Session>('session')
      .then((session) => {
        markSignedIn(session?.password_set !== false);
        return true;
      })
      .catch(() => false);
  }

  return probe;
};
