import { ref, watch } from 'vue';
import type { Session } from '@/common/types';
import { api } from '@/utils/api';

export const hasSession = ref(false);

// The device still has its factory password. Until the user sets another one the login page, which
// then asks for the new password, is the only page the router lets them open.
export const passwordChangeRequired = ref(false);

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
    passwordChangeRequired.value = false;
  }
}, { flush: 'sync' });

export const useSession = async (): Promise<boolean> => {
  if (hasSession.value) return true;
  if (!probe) {
    probe = api<Session>('session')
      .then((session) => {
        passwordChangeRequired.value = session?.password_change_required === true;
        hasSession.value = true;
        return true;
      })
      .catch(() => false);
  }

  return probe;
};
