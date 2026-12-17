<script lang="ts" setup>
import { ref } from 'vue';
import { useI18n } from 'vue-i18n';
import { useAlerts } from '@/common/alert';
import { markPasswordSet, passwordSet } from '@/common/session';
import { SettingsRefreshError, useSettings } from '@/common/settings';
import type { Settings } from '@/common/types';
import Button from '@/components/Button.vue';
import InfoRow from '@/components/InfoRow.vue';
import PasswordInput from '@/components/PasswordInput.vue';
import { addressAfterRename } from '@/utils/deviceAddress';
import { downloadFile, exportFileName } from '@/utils/downloadFile';
import { prepareSettingsImport, type SettingsImport } from '@/utils/settingsImport';

// The warning stays up longer than the "saved" toast: the user has to set the password by hand.
const PASS_SKIPPED_ALERT_TIMEOUT_MS = 10000;

const { t } = useI18n();
const fileInput = ref<any>();
const { data, initData, updateSettings } = useSettings();
const { showAlert } = useAlerts();
// A file that waits for the current password.
const pendingImport = ref<SettingsImport>();
const currentPassword = ref('');

defineProps<{ loadedMethod?: string; cmd: (command: string, confirmText?: string) => Promise<void> }>();

const downloadSettings = () => {
  const fileName = exportFileName('settings', 'json');
  const formattedData = JSON.stringify(data.value, null, 2);
  const file = new File([formattedData], fileName, {
    type: 'application/json'
  });

  downloadFile(fileName, file);
};

const cancelImport = () => {
  pendingImport.value = undefined;
  currentPassword.value = '';
};

const applyImport = async (prepared: SettingsImport) => {
  // A file with another hostname renames the device, as the name card does: a page opened by the old
  // name moves to the new one, or every next request of it would get 421, the re-read below included.
  const newHostname = prepared.settings.hostname;
  const target = newHostname ? addressAfterRename(location.href, initData.value?.hostname ?? '', newHostname) : null;
  try {
    await updateSettings(prepared.settings);
  } catch (err) {
    // updateSettings() has already told the user why; a file waiting for the current password stays.
    // A failed re-read still means the device took the file.
    console.error('Failed to load the settings file', err);
    if (!(err instanceof SettingsRefreshError)) {
      return;
    }
  }
  // Had the device no password, the one from the file is its first, and the device has answered
  // with a session for this browser.
  if (prepared.settings.pass !== undefined) {
    markPasswordSet();
  }
  cancelImport();
  if (prepared.passSkipped) {
    showAlert('import_pass_skipped', { type: 'warning', timeout: PASS_SKIPPED_ALERT_TIMEOUT_MS });
  }
  if (target !== null) {
    location.assign(target);
  }
};

const loadWithCurrentPassword = async () => {
  const prepared = pendingImport.value!;
  await applyImport({ ...prepared, settings: { ...prepared.settings, current_pass: currentPassword.value } });
};

const handleFileChange = () => {
  const reader = new FileReader();
  reader.onload = async () => {
    const prepared = prepareSettingsImport(
      JSON.parse(reader.result as string) as Settings, data.value!.login, passwordSet.value);
    fileInput.value!.value = null;
    if (prepared.needsCurrentPass) {
      pendingImport.value = prepared;
      return;
    }
    await applyImport(prepared);
  };
  reader.readAsText(fileInput.value.files[0]);
};
</script>

<template>
  <section class="card">
    <div class="card-header">
      <div class="title">{{ t('configuration') }}</div>
    </div>
    <div class="card-body">
      <InfoRow :label="t('export')">
        <Button @click="downloadSettings">{{ t('downloadSettings') }}</Button>
      </InfoRow>
      <InfoRow :label="t('import')">
        <Button @click="fileInput.click()">{{ t('uploadSettings') }}</Button>
        <input ref="fileInput" class="configuration-input" type="file" required accept=".json" @change="handleFileChange" />
      </InfoRow>
      <form v-if="pendingImport" class="configuration-currentPass" @submit.prevent="loadWithCurrentPassword">
        <div class="field">
          <label for="import-current-password">{{ t('current_password') }}</label>
          <PasswordInput
            id="import-current-password"
            v-model="currentPassword"
            name="import-current-password"
            autocomplete="current-password"
            required
          />
          <div class="hint">{{ t('import_current_password_hint') }}</div>
        </div>
        <div class="configuration-actions">
          <Button type="submit">{{ t('import_load') }}</Button>
          <Button type="button" variant="outline" data-test="import-cancel" @click="cancelImport">{{ t('cancel') }}</Button>
        </div>
      </form>
      <p class="configuration-hint">{{ t('secrets_not_in_file') }}</p>
      <InfoRow :label="t('reset')">
        <Button type="button" variant="danger" :disabled="loadedMethod === 'set_default_settings'" @click="cmd('set_default_settings', t('factory_reset_confirm'))">
          {{ t('set_default_settings') }}
        </Button>
      </InfoRow>
    </div>
  </section>
</template>

<style scoped>
.configuration-input {
  display: none;
}

.configuration-currentPass {
  display: flex;
  flex-direction: column;
  gap: 8px;
}

.configuration-actions {
  display: flex;
  gap: 8px;
}

.configuration-hint {
  margin: 0;
  font-size: 12px;
  color: var(--text-muted);
}
</style>

<i18n>
{
  "en": {
    "configuration": "Configuration",
    "export": "Export",
    "downloadSettings": "Download settings",
    "import": "Import",
    "uploadSettings": "Upload settings",
    "settingsUploaded": "Settings uploaded",
    "reset": "Reset",
    "set_default_settings": "Factory reset",
    "factory_reset_confirm": "Are you sure you want to do a factory reset?",
    "secrets_not_in_file": "Passwords are not saved to the file. Passwords the file does hold, written in by hand or saved by an older firmware, are loaded; the web interface one needs the current password, if one is set. The access point password from a file of an older firmware is not loaded: each device has its own.",
    "current_password": "Current password",
    "import_current_password_hint": "The file changes the username or the web interface password",
    "import_load": "Load",
    "cancel": "Cancel"
  },
  "ru": {
    "configuration": "Конфигурация",
    "export": "Экспорт",
    "downloadSettings": "Сохранить в файл",
    "import": "Импорт",
    "uploadSettings": "Загрузить из файла",
    "settingsUploaded": "Настройки импортированы",
    "reset": "Сброс к заводским настройкам",
    "set_default_settings": "Сбросить",
    "factory_reset_confirm": "Вы уверены, что хотите сделать сброс к заводским настройкам?",
    "secrets_not_in_file": "Пароли в файл не сохраняются. Пароли, которые в файле есть, вписанные вручную или сохранённые прежней прошивкой, загружаются; для пароля веб-интерфейса нужен текущий, если пароль задан. Пароль точки доступа из файла прежней прошивки не загружается: у каждого прибора он свой.",
    "current_password": "Текущий пароль",
    "import_current_password_hint": "Файл меняет имя пользователя или пароль веб-интерфейса",
    "import_load": "Загрузить",
    "cancel": "Отмена"
  },
  "kk": {
    "configuration": "Конфигурация",
    "export": "Экспорт",
    "downloadSettings": "Файлға сақтау",
    "import": "Импорт",
    "uploadSettings": "Файлдан жүктеу",
    "settingsUploaded": "Баптаулар жүктелді",
    "reset": "Қалпына келтіру",
    "set_default_settings": "Зауыттық баптауларға қайтару",
    "factory_reset_confirm": "Зауыттық баптауларға қайтаруды қалайсыз ба?",
    "secrets_not_in_file": "Құпиясөздер файлға сақталмайды. Файлдағы құпиясөздер, қолмен жазылған немесе бұрынғы микробағдарлама сақтаған, жүктеледі; веб-интерфейс құпиясөзі үшін ағымдағы құпиясөз қажет, егер ол орнатылған болса. Бұрынғы микробағдарлама файлындағы кіру нүктесінің құпиясөзі жүктелмейді: әр құрылғының өз құпиясөзі бар.",
    "current_password": "Ағымдағы құпиясөз",
    "import_current_password_hint": "Файл пайдаланушы атын немесе веб-интерфейс құпиясөзін өзгертеді",
    "import_load": "Жүктеу",
    "cancel": "Болдырмау"
  },
  "it": {
    "configuration": "Configurazione",
    "export": "Esporta",
    "downloadSettings": "Scarica impostazioni",
    "import": "Importa",
    "uploadSettings": "Carica impostazioni",
    "settingsUploaded": "Impostazioni caricate",
    "reset": "Ripristina",
    "set_default_settings": "Ripristino di fabbrica",
    "factory_reset_confirm": "Sei sicuro di voler ripristinare le impostazioni di fabbrica?",
    "secrets_not_in_file": "Le password non vengono salvate nel file. Quelle presenti nel file, scritte a mano o salvate da un firmware precedente, vengono caricate; per quella dell'interfaccia web serve la password attuale, se ne è impostata una. La password del punto di accesso da un file di un firmware precedente non viene caricata: ogni dispositivo ha la sua.",
    "current_password": "Password attuale",
    "import_current_password_hint": "Il file cambia il nome utente o la password dell'interfaccia web",
    "import_load": "Carica",
    "cancel": "Annulla"
  },
  "de": {
    "configuration": "Konfiguration",
    "export": "Export",
    "downloadSettings": "Einstellungen herunterladen",
    "import": "Import",
    "uploadSettings": "Einstellungen hochladen",
    "settingsUploaded": "Einstellungen hochgeladen",
    "reset": "Zurücksetzen",
    "set_default_settings": "Werkseinstellungen zurücksetzen",
    "factory_reset_confirm": "Möchten Sie wirklich auf Werkseinstellungen zurücksetzen?",
    "secrets_not_in_file": "Passwörter werden nicht in der Datei gespeichert. Passwörter, die die Datei enthält, von Hand eingetragen oder von einer älteren Firmware gespeichert, werden geladen; für das der Weboberfläche ist das aktuelle Passwort nötig, falls eines gesetzt ist. Das Passwort des Zugangspunkts aus der Datei einer älteren Firmware wird nicht geladen: Jedes Gerät hat sein eigenes.",
    "current_password": "Aktuelles Passwort",
    "import_current_password_hint": "Die Datei ändert den Benutzernamen oder das Passwort der Weboberfläche",
    "import_load": "Laden",
    "cancel": "Abbrechen"
  }
}
</i18n>
