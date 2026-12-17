import { isAcceptableNewPassword } from '@/common/credentials';
import type { Settings } from '@/common/types';

export interface SettingsImport {
  // What goes to POST /settings; current_pass is added to it once the user has typed it.
  settings: Settings;
  // The file changes the login or the web interface password, which a device with a password takes
  // only together with the current one.
  needsCurrentPass: boolean;
  // The file held a web interface password the device would refuse, e.g. admin, the factory password
  // of earlier versions, so it is left out rather than have the device refuse the whole file.
  passSkipped: boolean;
}

// This firmware never saves passwords to the file, so a password in it was either written in by
// hand or saved by an older firmware, which saved all of them in plain text. The Wi-Fi network key
// and the web interface password load either way. The access point password loads only from a file
// of this firmware (it has ap_pass_source): in an older one it is usually the other device's own,
// derived from its MAC, and would replace the unique password of this one.
export const prepareSettingsImport = (file: Settings, currentLogin: string, passwordSet: boolean): SettingsImport => {
  const settings: Settings = JSON.parse(JSON.stringify(file));
  delete settings.current_pass;

  if (settings.wifi && (settings.wifi.ap_pass_source === undefined)) {
    delete settings.wifi.ap_pass;
  }

  const login = settings.login ?? currentLogin;
  let passSkipped = false;
  if ((settings.pass !== undefined) && (!isAcceptableNewPassword(settings.pass, login))) {
    delete settings.pass;
    passSkipped = true;
  }

  const needsCurrentPass = passwordSet && ((settings.pass !== undefined) || (login !== currentLogin));
  return { settings, needsCurrentPass, passSkipped };
};
