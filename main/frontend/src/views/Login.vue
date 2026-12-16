<script setup lang="ts">
import { computed, reactive, ref } from 'vue';
import { useI18n } from 'vue-i18n';
import { useRoute, useRouter } from 'vue-router';
import Logo from '@/assets/logo.svg?component';
import { useAlerts } from '@/common/alert';
import { changeLang, languages, Locale } from '@/i18n';
import { documentation } from '@/common/links';
import type { Auth, UpdateSettingsResponse } from '@/common/types';
import AlertsWrapper from '@/components/AlertsWrapper.vue';
import { ApiError, api } from '@/utils/api';
import { useHostname } from '@/common/hostname';
import { dismissPasswordOffer, forgetPasswordOfferDismissal, passwordOfferDismissed } from '@/common/passwordOffer';
import { hasSession, passwordSet } from '@/common/session';
import { settingsErrorMessage } from '@/common/settings';

// What the firmware's validate_login() and validate_password() accept.
const LOGIN_MAX_LENGTH = 31;
const LOGIN_PATTERN = '[A-Za-z0-9_\\-]+';
const PASSWORD_MIN_LENGTH = 8;
const PASSWORD_MAX_LENGTH = 31;
const PASSWORD_PATTERN = '[\\x20-\\x7E]+';

const { t, locale } = useI18n();
const router = useRouter();
const route = useRoute();
const { showAlert } = useAlerts();
const data = reactive({ login: '', pass: '' });
const newCredentials = reactive({ login: '', pass: '', repeat: '' });
const isLoading = ref(false);
const { hostname } = useHostname();

// The device has no password, and the user has neither set one nor declined to on this browser.
const offerPassword = computed(() => hasSession.value && !passwordSet.value && !passwordOfferDismissed.value);

const loginInvalid = computed(() =>
  !!newCredentials.login && !new RegExp(`^${LOGIN_PATTERN}$`).test(newCredentials.login));
const newPasswordEqualsLogin = computed(() => !!newCredentials.login && newCredentials.pass === newCredentials.login);
const repeatDiffers = computed(() => !!newCredentials.repeat && newCredentials.repeat !== newCredentials.pass);
const newCredentialsProblem = computed(() => {
  if (loginInvalid.value) {
    return t('wrong_username');
  }
  if (newPasswordEqualsLogin.value) {
    return t('error_password_equals_login');
  }
  return repeatDiffers.value ? t('passwords_differ') : '';
});
const canSaveCredentials = computed(() =>
  !!newCredentials.login
  && !loginInvalid.value
  && new RegExp(`^${PASSWORD_PATTERN}$`).test(newCredentials.pass)
  && newCredentials.pass.length >= PASSWORD_MIN_LENGTH
  && newCredentials.pass.length <= PASSWORD_MAX_LENGTH
  && newCredentials.repeat === newCredentials.pass
  && !newPasswordEqualsLogin.value
);

const onLangChange = (e: Event) => {
  changeLang((e.target as HTMLSelectElement).value as Locale);
};

const goToRequestedPage = () => router.push(route.query.redirect ? `/${route.query.redirect}` : '/');

const login = async () => {
  isLoading.value = true;
  try {
    const response = await api<Auth>('auth', { method: 'POST', json: data });
    if (response.auth) {
      passwordSet.value = response.password_set !== false;
      if (passwordSet.value) {
        forgetPasswordOfferDismissal();
      }
      // Mark the session authed before navigating so the post-login guard passes
      // without issuing another /session probe.
      hasSession.value = true;
      await goToRequestedPage();
    } else if (response.retry_after) {
      showAlert(t('too_many_attempts', { s: response.retry_after }));
    } else {
      showAlert(t('wrong_credentials'));
    }
  } finally {
    isLoading.value = false;
  }
};

// The device answers with a session cookie: whoever set the first password stays logged in.
const saveCredentials = async () => {
  isLoading.value = true;
  try {
    await api<UpdateSettingsResponse>('settings', {
      method: 'POST',
      json: { login: newCredentials.login, pass: newCredentials.pass },
    });
    passwordSet.value = true;
    await goToRequestedPage();
  } catch (err) {
    showAlert(t(err instanceof ApiError ? settingsErrorMessage(err.deviceError) : 'connection_error'));
  } finally {
    isLoading.value = false;
  }
};

const declinePasswordOffer = async () => {
  dismissPasswordOffer();
  await goToRequestedPage();
};
</script>

<template>
  <div class="login-viewport">
    <div class="login-left">
      <Logo class="login-logo" alt="Wiren Board" />

      <div class="login-stack">
        <div v-if="hostname" class="login-chip">
          <span class="chip-kind">WB-MGE v3</span>
          <span class="chip-sep"></span>
          <a class="chip-id" :href="`http://${hostname}.local`" target="_blank" rel="noopener noreferrer">{{ hostname }}</a>
        </div>

        <div v-if="offerPassword" class="login-hero">
          <h1>{{ t('offer_heading') }}</h1>
          <p>{{ t('offer_description') }}</p>
        </div>
        <div v-else class="login-hero">
          <h1 v-html="t('heading')"></h1>
          <p>{{ t('description') }}</p>
        </div>

        <form v-if="offerPassword" @submit.prevent="saveCredentials">
          <div class="login-field">
            <label for="new-username">{{ t('login') }}</label>
            <input
              id="new-username"
              v-model="newCredentials.login"
              name="new-username"
              type="text"
              autocomplete="username"
              :maxlength="LOGIN_MAX_LENGTH"
              :pattern="LOGIN_PATTERN"
              required
              autofocus
            />
          </div>
          <div class="login-field">
            <label for="new-password">{{ t('password') }}</label>
            <input
              id="new-password"
              v-model="newCredentials.pass"
              name="new-password"
              type="password"
              autocomplete="new-password"
              :minlength="PASSWORD_MIN_LENGTH"
              :maxlength="PASSWORD_MAX_LENGTH"
              :pattern="PASSWORD_PATTERN"
              required
            />
          </div>
          <div class="login-field">
            <label for="repeat-password">{{ t('repeat_password') }}</label>
            <input
              id="repeat-password"
              v-model="newCredentials.repeat"
              name="repeat-password"
              type="password"
              autocomplete="new-password"
              :maxlength="PASSWORD_MAX_LENGTH"
              required
            />
          </div>
          <p class="login-hint">{{ t('new_password_hint') }}</p>
          <p v-if="newCredentialsProblem" class="login-problem">{{ newCredentialsProblem }}</p>
          <div class="login-actions">
            <button type="submit" :disabled="isLoading || !canSaveCredentials">{{ t('save_password') }}</button>
            <button type="button" class="login-decline" :disabled="isLoading" @click="declinePasswordOffer">
              {{ t('not_now') }}
            </button>
          </div>
          <div class="login-links">
            <a :href="documentation" target="_blank">{{ t('documentation') }}</a>
            <label class="login-lang-wrapper">
              <select v-model="locale" class="login-lang" @change="onLangChange">
                <option v-for="(lang, code) in languages" :key="code" :value="code">{{ lang }}</option>
              </select>
            </label>
          </div>
        </form>

        <form v-else @submit.prevent="login">
          <div class="login-field">
            <label for="username">{{ t('login') }}</label>
            <input id="username" v-model="data.login" name="username" type="text" autocomplete="username" autofocus />
          </div>
          <div class="login-field">
            <label for="password">{{ t('password') }}</label>
            <input id="password" v-model="data.pass" name="pass" type="password" autocomplete="current-password" />
          </div>
          <div class="login-actions">
            <button type="submit" :disabled="isLoading || !data.login || !data.pass">{{ t('sign_in') }}</button>
          </div>
          <div class="login-links">
            <a :href="documentation" target="_blank">{{ t('documentation') }}</a>
            <label class="login-lang-wrapper">
              <select v-model="locale" class="login-lang" @change="onLangChange">
                <option v-for="(lang, code) in languages" :key="code" :value="code">{{ lang }}</option>
              </select>
            </label>
          </div>
        </form>
      </div>

      <div class="login-colophon"><a href="https://wirenboard.com" target="_blank" rel="noopener noreferrer">wirenboard.com</a></div>
    </div>

    <div class="login-right"></div>
    <AlertsWrapper />
  </div>
</template>

<style scoped>
.login-viewport {
  min-height: 100dvh;
  display: grid;
  grid-template-columns: 1fr 1fr;
  background: var(--bg-sidebar);
}

.login-left {
  position: relative;
  padding: 48px 80px;
  display: flex;
  flex-direction: column;
  justify-content: space-between;
  border-right: 1px solid var(--border-sidebar);
  background:
    radial-gradient(circle at 30% 30%, rgba(77, 184, 116, 0.22) 0%, transparent 55%),
    radial-gradient(circle at 70% 80%, rgba(77, 184, 116, 0.10) 0%, transparent 50%),
    var(--bg-sidebar);

  @media (max-width: 900px) {
    border-right: none;
    border-bottom: 1px solid var(--border-sidebar);
    padding: 40px;
  }
}

.login-logo {
  height: 22px;
  width: auto;
  display: block;
  opacity: 0.92;
  align-self: flex-start; /* pin logo to the left edge of the flex column */
}

.login-logo :deep(svg) {
  height: 22px;
  width: auto;
  display: block;
}

.login-stack {
  width: 380px;
  max-width: 100%;
}

.login-chip {
  display: inline-flex;
  align-items: center;
  gap: 10px;
  padding: 5px 12px;
  border: 1px solid var(--border-sidebar);
  border-radius: 999px;
  background: color-mix(in oklch, var(--bg-sidebar) 80%, black);
  font-family: var(--font-mono);
  font-size: 11.8px; /* +0.8px for Roboto */
  letter-spacing: 0.02em;
  margin-bottom: 18px;
}

.chip-kind {
  color: var(--brand-on-dark);
  font-weight: 600;
}

.chip-sep {
  width: 1px;
  height: 12px;
  background: var(--border-sidebar);
}

.chip-id {
  color: var(--text-on-dark-muted);
  text-decoration: none;
}

.chip-id:hover {
  text-decoration: underline;
}

.login-hero {
  margin-bottom: 36px;
}

.login-hero h1 {
  font-size: 26.8px; /* +0.8px for Roboto */
  font-weight: 600;
  letter-spacing: -0.01em;
  line-height: 1.22;
  margin: 0 0 14px;
  color: #fff;
}

.login-hero :deep(h1 em) {
  font-style: normal;
  color: var(--brand-on-dark);
}

.login-hero p {
  font-size: 13.8px; /* +0.8px for Roboto */
  line-height: 1.6;
  color: var(--text-on-dark-muted);
  margin: 0;
}

.login-field {
  display: flex;
  flex-direction: column;
  gap: 6px;
}

.login-field + .login-field {
  margin-top: 18px;
}

.login-field label {
  font-size: 11.8px; /* +0.8px for Roboto */
  color: var(--text-on-dark-muted);
  text-transform: uppercase;
  letter-spacing: 0.08em;
  font-weight: 500;
}

.login-field input {
  width: 100%;
  height: 34px;
  background: transparent;
  border: 0;
  border-bottom: 1px solid rgba(138, 148, 163, 0.4);
  color: var(--text-on-dark);
  padding: 0 0 8px;
  font-family: var(--font-mono);
  font-size: 14.8px; /* +0.8px for Roboto */
  transition: border-color 0.12s;
  border-radius: 0;
}

.login-field input:focus {
  outline: none;
  border-bottom-color: var(--brand-on-dark);
}

.login-hint,
.login-problem {
  margin: 14px 0 0;
  font-size: 12.8px; /* +0.8px for Roboto */
  line-height: 1.5;
}

.login-hint {
  color: var(--text-on-dark-muted);
}

.login-problem {
  color: color-mix(in oklch, var(--danger-color) 70%, white);
}

.login-actions {
  margin-top: 26px;
}

.login-actions button {
  width: 100%;
  height: 40px;
  border: 0;
  border-radius: 6px;
  background: var(--brand-on-dark);
  color: #0e1114;
  font-size: 13.8px; /* +0.8px for Roboto */
  font-weight: 600;
  letter-spacing: 0.01em;
  cursor: pointer;
  font-family: inherit;
  transition: opacity 0.12s;
}

.login-actions button:hover:not(:disabled) {
  opacity: 0.85;
}

.login-actions button:disabled {
  opacity: 0.45;
  cursor: not-allowed;
}

.login-actions button.login-decline {
  margin-top: 10px;
  border: 1px solid var(--border-sidebar);
  background: transparent;
  color: var(--text-on-dark-muted);
  font-weight: 500;
}

.login-actions button.login-decline:hover:not(:disabled) {
  color: #fff;
  opacity: 1;
}

.login-links {
  margin-top: 22px;
  display: flex;
  justify-content: space-between;
  align-items: center;
  font-size: 12.8px; /* +0.8px for Roboto */
  color: var(--text-on-dark-muted);
}

.login-links a {
  color: var(--text-on-dark-muted);
  text-decoration: none;
  cursor: pointer;
}

.login-links a:hover {
  color: #fff;
}

.login-lang-wrapper {
  display: flex;
  align-items: center;
}

.login-lang {
  border: 0;
  box-shadow: none;
  font-size: 12.8px; /* +0.8px for Roboto */
  background: none;
  color: var(--text-on-dark-muted);
  cursor: pointer;
  padding-right: 4px;
  height: auto;
}

.login-lang:hover {
  color: #fff;
}

/* Chromium lets an <option> inherit `color` from its <select>, and :hover stays live
   while the popup is open — pin both colours or the list goes white on white (SOFT-7354). */
.login-lang option {
  background-color: var(--bg-surface);
  color: var(--text-color);
}

.login-colophon {
  font-size: 11.8px; /* +0.8px for Roboto */
  color: var(--text-on-dark-dim);
  font-family: var(--font-mono);
}

.login-colophon a {
  color: var(--text-on-dark-dim); /* inherit the dim grey from the parent instead of browser blue */
  text-decoration: none;
}

.login-right {
  background: var(--bg-sidebar);

  @media (max-width: 900px) {
    display: none;
  }
}

@media (max-width: 900px) {
  .login-viewport {
    grid-template-columns: 1fr;
  }
}
</style>

<i18n>
{
  "en": {
    "title": "WB-MGE v3 interface",
    "sign_in": "Login",
    "documentation": "Documentation",
    "wrong_credentials": "Please enter correct login and password",
    "too_many_attempts": "Too many failed attempts. Try again in {s} s",
    "offer_heading": "Set a username and password",
    "offer_description": "Anyone on the network can open the web interface now. Set a username and password to close it.",
    "repeat_password": "Repeat the password",
    "new_password_hint": "8 to 31 characters: Latin letters, digits, spaces and special characters. It must differ from the username.",
    "passwords_differ": "The passwords do not match",
    "save_password": "Save and continue",
    "not_now": "Not now",
    "wrong_username": "Username: Latin letters, digits, hyphens and underscores",
    "description": "Sign in to configure serial ports, inspect live traffic, and manage the register map that the gateway auto-discovers from the bus.",
    "heading": "MGE: Your&nbsp;<em>Swiss Army Knife</em>&nbsp;for Modbus"
  },
  "ru": {
    "title": "Интерфейс WB-MGE v3",
    "sign_in": "Войти",
    "documentation": "Документация",
    "wrong_credentials": "Введены неверные логин или пароль",
    "too_many_attempts": "Слишком много неудачных попыток. Повторите через {s} с",
    "offer_heading": "Задайте имя пользователя и пароль",
    "offer_description": "Сейчас веб-интерфейс открыт всем, кто есть в сети. Задайте имя пользователя и пароль, чтобы закрыть доступ.",
    "repeat_password": "Повторите пароль",
    "new_password_hint": "От 8 до 31 символа: латиница, цифры, пробел и спецсимволы. Не должен совпадать с именем пользователя.",
    "passwords_differ": "Пароли не совпадают",
    "save_password": "Сохранить и продолжить",
    "not_now": "Не сейчас",
    "wrong_username": "Имя пользователя: латиница, цифры, дефисы и нижние подчёркивания",
    "description": "Войдите, чтобы настроить последовательные порты, просматривать трафик и управлять картой регистров, автоматически обнаруживаемых шлюзом.",
    "heading": "MGE:&nbsp;<em>швейцарский нож</em>&nbsp;для Modbus"
  },
  "kk": {
    "title": "WB-MGE интерфейсі",
    "sign_in": "Кіру",
    "documentation": "Құжаттама",
    "wrong_credentials": "Логин немесе құпиясөз қате енгізілді",
    "too_many_attempts": "Сәтсіз әрекеттер тым көп. {s} с кейін қайталаңыз",
    "offer_heading": "Пайдаланушы аты мен құпиясөзді орнатыңыз",
    "offer_description": "Қазір веб-интерфейсті желідегі кез келген адам аша алады. Қолжетімділікті жабу үшін пайдаланушы аты мен құпиясөзді орнатыңыз.",
    "repeat_password": "Құпиясөзді қайталаңыз",
    "new_password_hint": "8-ден 31-ге дейін таңба: латын әріптері, сандар, бос орын және арнайы таңбалар. Пайдаланушы атымен сәйкес келмеуі керек.",
    "passwords_differ": "Құпиясөздер сәйкес келмейді",
    "save_password": "Сақтау және жалғастыру",
    "not_now": "Қазір емес",
    "wrong_username": "Пайдаланушы аты: латын әріптері, сандар, дефис және астыңғы сызықша",
    "description": "Сериялық порттарды конфигурациялау, тікелей трафикті тексеру және шлюз автоматты түрде анықтайтын регистрлер картасын басқару үшін кіріңіз.",
    "heading": "MGE: Modbus үшін сіздің&nbsp;<em>швейцариялық пышағыңыз</em>"
  },
  "it": {
    "title": "Interfaccia WB-MGE v3",
    "sign_in": "Accedi",
    "documentation": "Documentazione",
    "wrong_credentials": "Inserisci login e password corretti",
    "too_many_attempts": "Troppi tentativi falliti. Riprova tra {s} s",
    "offer_heading": "Imposta nome utente e password",
    "offer_description": "Ora chiunque sia in rete può aprire l'interfaccia web. Imposta nome utente e password per chiudere l'accesso.",
    "repeat_password": "Ripeti la password",
    "new_password_hint": "Da 8 a 31 caratteri: lettere latine, cifre, spazi e caratteri speciali. Deve essere diversa dal nome utente.",
    "passwords_differ": "Le password non coincidono",
    "save_password": "Salva e continua",
    "not_now": "Non ora",
    "wrong_username": "Nome utente: lettere latine, cifre, trattini e underscore",
    "description": "Accedi per configurare le porte seriali, ispezionare il traffico in tempo reale e gestire la mappa dei registri rilevati automaticamente dal gateway.",
    "heading": "MGE: Il vostro&nbsp;<em>coltellino svizzero</em>&nbsp;per Modbus"
  },
  "de": {
    "title": "WB-MGEv3-Oberfläche",
    "sign_in": "Einloggen",
    "documentation": "Dokumentation",
    "wrong_credentials": "Bitte korrekten Benutzernamen und Passwort eingeben",
    "too_many_attempts": "Zu viele fehlgeschlagene Versuche. Erneut versuchen in {s} s",
    "offer_heading": "Benutzername und Passwort festlegen",
    "offer_description": "Derzeit kann jeder im Netzwerk die Weboberfläche öffnen. Legen Sie Benutzername und Passwort fest, um den Zugang zu schließen.",
    "repeat_password": "Passwort wiederholen",
    "new_password_hint": "8 bis 31 Zeichen: lateinische Buchstaben, Ziffern, Leerzeichen und Sonderzeichen. Es muss sich vom Benutzernamen unterscheiden.",
    "passwords_differ": "Die Passwörter stimmen nicht überein",
    "save_password": "Speichern und fortfahren",
    "not_now": "Nicht jetzt",
    "wrong_username": "Benutzername: lateinische Buchstaben, Ziffern, Bindestriche und Unterstriche",
    "description": "Melden Sie sich an, um serielle Ports zu konfigurieren, den Live-Datenverkehr zu überwachen und die vom Gateway automatisch erkannte Registerkarte zu verwalten.",
    "heading": "MGE: Ihr&nbsp;<em>Schweizer Taschenmesser</em>&nbsp;für Modbus"
  }
}
</i18n>
