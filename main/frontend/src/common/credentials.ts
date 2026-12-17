// The login and the web interface password as the firmware's validate_login() and
// validate_password() accept them. The patterns go into the inputs' `pattern` attribute, which
// anchors them by itself.
export const LOGIN_MAX_LENGTH = 31;
export const LOGIN_PATTERN = '[A-Za-z0-9_\\-]+';
export const PASSWORD_MIN_LENGTH = 8;
export const PASSWORD_MAX_LENGTH = 31;
export const PASSWORD_PATTERN = '[\\x20-\\x7E]+';

const LOGIN_REGEXP = new RegExp(`^${LOGIN_PATTERN}$`);
const PASSWORD_REGEXP = new RegExp(`^${PASSWORD_PATTERN}$`);

export const isValidLogin = (login: string): boolean => (login.length <= LOGIN_MAX_LENGTH) && LOGIN_REGEXP.test(login);

// A new web interface password the device takes: besides the characters and the length, the
// firmware refuses one equal to the login.
export const isAcceptableNewPassword = (pass: string, login: string): boolean =>
  PASSWORD_REGEXP.test(pass)
  && (pass.length >= PASSWORD_MIN_LENGTH)
  && (pass.length <= PASSWORD_MAX_LENGTH)
  && (pass !== login);
