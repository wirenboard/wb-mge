import { ref } from 'vue';

// "Not now" on the offer to set a password is remembered by this browser only: whoever opens the
// device from another one is offered it once too. Seeing the device with a password forgets it, so
// after a factory reset the offer comes back.
export const PASSWORD_OFFER_STORAGE_KEY = 'wb-mge.password-offer-dismissed';

const readDismissed = (): boolean => {
  try {
    return localStorage.getItem(PASSWORD_OFFER_STORAGE_KEY) === 'true';
  } catch {
    return false;
  }
};

export const passwordOfferDismissed = ref(readDismissed());

export const dismissPasswordOffer = () => {
  passwordOfferDismissed.value = true;
  try {
    localStorage.setItem(PASSWORD_OFFER_STORAGE_KEY, 'true');
  } catch {
    // Storage is off (a private window): the offer stays dismissed until the page is loaded again.
  }
};

export const forgetPasswordOfferDismissal = () => {
  passwordOfferDismissed.value = false;
  try {
    localStorage.removeItem(PASSWORD_OFFER_STORAGE_KEY);
  } catch {
    // Nothing was stored then either.
  }
};
