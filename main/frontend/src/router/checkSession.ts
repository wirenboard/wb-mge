import type { NavigationGuardReturn, RouteLocation } from 'vue-router';
import { passwordChangeRequired, useSession } from '@/common/session';

// Brings the user back to the page they asked for once they are through the login page.
const redirectQuery = (to: RouteLocation) =>
  (to.meta.menuName && to.meta.menuName !== 'dashboard' ? { redirect: to.meta.menuName as string } : undefined);

export const checkSession = async (to: RouteLocation): Promise<NavigationGuardReturn> => {
  const session = await useSession();

  if (session && passwordChangeRequired.value) {
    if (to.path === '/login') {
      return;
    }
    return { path: '/login', query: redirectQuery(to) };
  }

  if (to.path === '/login' && session) {
    return { path: to.query.redirect === 'dashboard' ? '' : to.query.redirect as string };
  }

  if (to.meta.requiresAuth && !session) {
    return { path: '/login', query: redirectQuery(to) };
  }
};
