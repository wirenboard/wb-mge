<script lang="ts" setup>
import { ref } from 'vue';
import { useI18n } from 'vue-i18n';
import { useSettings } from '@/common/settings';
import type { Settings } from '@/common/types';
import Button from '@/components/Button.vue';
import InfoRow from '@/components/InfoRow.vue';
import { downloadFile, exportFileName } from '@/utils/downloadFile';

const { t } = useI18n();
const fileInput = ref<any>();
const { data, updateSettings } = useSettings();

defineProps<{ loadedMethod?: string; cmd: (command: string, confirmText?: string) => Promise<void> }>();

const downloadSettings = () => {
  const fileName = exportFileName('settings', 'json');
  const formattedData = JSON.stringify(data.value, null, 2);
  const file = new File([formattedData], fileName, {
    type: 'application/json'
  });

  downloadFile(fileName, file);
};

const handleFileChange = () => {
  const reader = new FileReader();
  reader.onload = async () => {
    // A file saved by an older firmware still holds the passwords. The device would refuse the whole
    // file over the web interface one, whose change needs the current password, and the hint
    // promises that loading a file changes none of them.
    const imported = JSON.parse(reader.result as string) as Settings;
    delete imported.pass;
    delete imported.current_pass;
    delete imported.wifi?.sta_pass;
    delete imported.wifi?.ap_pass;
    await updateSettings(imported);
    fileInput.value!.value = null;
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
    "secrets_not_in_file": "Passwords — of the web interface, of the Wi-Fi access point and of the Wi-Fi network — are not saved to the file, and loading a file does not change them. After loading a client Wi-Fi setup on another device, enter the network key again."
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
    "secrets_not_in_file": "Пароли веб-интерфейса, точки доступа Wi-Fi и Wi-Fi-сети в файл не сохраняются, а загрузка файла их не меняет. Если загрузить на другой прибор настройки клиента Wi-Fi, введите пароль сети заново."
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
    "secrets_not_in_file": "Веб-интерфейстің, Wi-Fi кіру нүктесінің және Wi-Fi желісінің құпиясөздері файлға сақталмайды, ал файлды жүктеу оларды өзгертпейді. Wi-Fi клиент баптауларын басқа құрылғыға жүктегенде желі құпиясөзін қайта енгізіңіз."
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
    "secrets_not_in_file": "Le password dell'interfaccia web, del punto di accesso Wi-Fi e della rete Wi-Fi non vengono salvate nel file, e il caricamento del file non le modifica. Dopo aver caricato una configurazione client Wi-Fi su un altro dispositivo, reinserisci la chiave di rete."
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
    "secrets_not_in_file": "Die Passwörter der Weboberfläche, des WLAN-Zugangspunkts und des WLAN-Netzes werden nicht in der Datei gespeichert, und das Laden einer Datei ändert sie nicht. Nach dem Laden einer WLAN-Client-Konfiguration auf ein anderes Gerät den Netzwerkschlüssel erneut eingeben."
  }
}
</i18n>
