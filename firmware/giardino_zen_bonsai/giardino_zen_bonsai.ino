/*
  ============================================================================
  Giardino zen con bonsai - LED UV per caricare il filamento fosforescente
  Progetto : https://www.emgi.it  (Massimiliano Sandrin, licenza MIT)
             impostazioni e collegamenti: README.md
  Data     : 24/12/2026 (1.0.0)          Versione: vedi FW_VERSION
  Scheda   : Wemos D1 mini (ESP8266)   FQBN: esp8266:esp8266:d1_mini
             Flash 4MB (FS:2MB OTA:~1019KB) - impostazione predefinita
  Librerie : PubSubClient, ArduinoJson 7, LittleFS, ArduinoOTA,
             ESP8266WebServer, ESP8266mDNS (del core)
  PAGINA WEB: http://<IP>/ e http://giardino-zen.local/  (porta 80, nessun login: rete di casa)
             GET /api/stato   POST /api/imposta (JSON)   POST /api/comando (JSON)
  ----------------------------------------------------------------------------
  COLLEGAMENTI
   D1 (GPIO5)  -> uscita LED UV, attiva ALTA, PWM 1 kHz: base del BC337 (resistenza di base),
                  il BC337 pilota il 2SD882 lato massa (catodo striscia UV / LED lanterna).
                  All'avvio messa subito a LOW.
   D2 (GPIO4)  -> pulsante momentaneo -> GND (INPUT_PULLUP interno, antirimbalzo a millis)
   A0          -> fotoresistenza GL5528 verso 3V3, resistenza 10 k da A0 a GND
                  (piu' luce = valore piu' alto, 0-1023 -> 0-100 %)
   USB / 5V    -> alimentazione D1 mini; GND comune con l'alimentatore dei LED UV.
  ----------------------------------------------------------------------------
  LOGICA (vedi README per i dettagli)
   AUTO: buio (luce < soglia per 30 s) -> ciclo ACCESO T_ON / SPENTO T_OFF finche' e' buio.
         Luce (> soglia + isteresi per 30 s) -> LED spenti, ciclo azzerato (si riparte da ACCESO).
         La fotoresistenza vede i LED UV: si usano SOLO letture a LED spenti da almeno 3 s.
         A LED accesi ogni INTERVALLO_VERIFICA: LED spenti 3 s, media degli ultimi 500 ms;
         se e' luce, conferma restando spenti 30 s (poi giorno), se torna buio il ciclo riprende
         da dov'era (i tempi della fase restano fermi durante verifica e conferma).
   MANUALE: pressione breve = accende/spegne a mano per DURATA_MANUALE (0 = senza scadenza),
         poi torna in AUTO. Pressione lunga 2 s = torna subito in AUTO (2 lampeggi).
         AUTO disattivato da web/HA: solo manuale, senza scadenza.
  Tempi: tutto con millis() e accumulatori (differenze senza segno): nessun problema con
  l'overflow di millis() dopo 49,7 giorni.
  ============================================================================
*/

#include <ESP8266WiFi.h>
#include <ArduinoOTA.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <LittleFS.h>
#include <ESP8266WebServer.h>
#include <ESP8266mDNS.h>
#include "secrets.h"
#include "pagina_web.h"

// ------------------------------- CONFIGURAZIONE ------------------------------
#define FW_VERSION       "1.0.0"
#define DEVICE_ID        "giardino_zen"            // topic e unique_id
#define DEVICE_NAME      "Giardino Zen"
#define DEVICE_MODEL     "Giardino zen bonsai - LED UV (Wemos D1 mini)"
#define HOSTNAME         "giardino-zen"            // rete, OTA e mDNS
#define DISCOVERY_PREFIX "homeassistant"

#define DEBUG_SERIALE    1      // 1 = messaggi sulla seriale USB a 115200

const uint8_t  PIN_LED      = 5;     // D1
const uint8_t  PIN_PULSANTE = 4;     // D2
const uint8_t  PIN_LDR      = A0;

const uint32_t PWM_FREQ_HZ  = 1000;
const uint16_t PWM_RANGE    = 1000;  // duty 0-1000 (intensita' % x 10)

// Letture della fotoresistenza
const uint32_t CAMPIONE_MS      = 50;     // una lettura ogni 50 ms
const uint8_t  N_CAMPIONI       = 10;     // media mobile di 10 letture = 500 ms
const uint32_t ASSESTAMENTO_MS  = 3000;   // dopo ogni spegnimento si ignorano le letture per 3 s (CdS lente)
const uint32_t VERIFICA_MS      = 3000;   // durata dello spegnimento di verifica
const uint32_t FINESTRA_MS      = 500;    // la verifica legge negli ultimi 500 ms
const uint32_t VERIFICA_MAX_MS  = 10000;  // sicurezza: verifica mai piu' lunga di cosi'
const uint32_t TEMPO_BUIO_MS    = 30000;  // buio consecutivo per far partire il ciclo
const uint32_t TEMPO_LUCE_MS    = 30000;  // luce consecutiva per tornare giorno (anche la conferma)
const uint32_t CONFERMA_MAX_MS  = 60000;  // sicurezza: conferma mai piu' lunga di cosi'

// Pulsante
const uint32_t DEBOUNCE_MS        = 30;
const uint32_t PRESSIONE_LUNGA_MS = 2000;
const uint32_t LAMPEGGIO_MS       = 150;  // 2 lampeggi: acceso 150 / spento 150 / acceso 150 / spento 150

// Varie
const uint32_t SALVA_RITARDO_MS = 2000;   // salva le impostazioni 2 s dopo l'ultima modifica
const uint32_t STATO_MS         = 1000;   // controllo cambi da pubblicare su MQTT
const uint32_t LUCE_PUBBL_MS    = 30000;  // luce su MQTT al massimo ogni 30 s (o se cambia di 1 %)
const float    LUCE_DELTA       = 1.0f;
const uint32_t DIAG_MS          = 60000;
const uint32_t MQTT_RIPROVA_MIN = 5000;   // riconnessione MQTT: 5 s, poi raddoppia fino a 60 s
const uint32_t MQTT_RIPROVA_MAX = 60000;
const uint32_t WIFI_RIPROVA_MS  = 30000;

// ------------------------------- PARAMETRI -----------------------------------
// Tabella unica per pagina web, Home Assistant, salvataggio e limiti.
enum ParamId : uint8_t { P_SOGLIA, P_ISTERESI, P_MIN_ACCESO, P_MIN_SPENTO, P_INTENSITA,
                         P_DURATA_MAN, P_INTERVALLO, N_PARAM };
struct Param {
  const char* id; const char* nome; float minimo, massimo, passo, predef;
  const char* unita; const char* icona; bool numeroHA;  // false = in HA si regola dalla luce (brightness)
};
const Param PARAM[N_PARAM] = {
  { "soglia",              "Soglia buio",          0,   100, 0.1f, 15,  "%",   "mdi:weather-sunset-down",   true  },
  { "isteresi",            "Isteresi",             0,    30, 0.1f,  5,  "%",   "mdi:arrow-expand-vertical", true  },
  { "minuti_acceso",       "Minuti accesi",        1,   720, 1,    60,  "min", "mdi:timer-play-outline",    true  },
  { "minuti_spento",       "Minuti spenti",        1,   720, 1,    60,  "min", "mdi:timer-pause-outline",   true  },
  { "intensita",           "Intensita' LED",       5,   100, 1,   100,  "%",   "mdi:brightness-percent",    false },
  { "durata_manuale",      "Durata manuale",       0,   720, 1,    60,  "min", "mdi:hand-back-right",       true  },
  { "intervallo_verifica", "Intervallo verifica",  1,    60, 1,    10,  "min", "mdi:magnify-scan",          true  },
};

struct Impostazioni {
  float v[N_PARAM];
  bool  automatico;
};
Impostazioni imp, impSalvate;

// ------------------------------- TOPIC MQTT ----------------------------------
const char* T_STATUS    = DEVICE_ID "/status";
const char* T_LED_STATE = DEVICE_ID "/led/state";
const char* T_LED_SET   = DEVICE_ID "/led/set";
const char* T_AUTO_ST   = DEVICE_ID "/automatico/state";
const char* T_AUTO_SET  = DEVICE_ID "/automatico/set";
const char* T_LUCE      = DEVICE_ID "/luce/state";
const char* T_FASE      = DEVICE_ID "/fase/state";
const char* T_MINUTI    = DEVICE_ID "/minuti_rimanenti/state";
const char* T_BUIO      = DEVICE_ID "/buio/state";
const char* T_RSSI      = DEVICE_ID "/rssi/state";
const char* T_UPTIME    = DEVICE_ID "/uptime/state";
const char* T_IP        = DEVICE_ID "/ip/state";
const char* T_RIAVVIO   = DEVICE_ID "/riavvio/set";
const char* T_HA_STATUS = DISCOVERY_PREFIX "/status";
// numeri: giardino_zen/<id>/state e giardino_zen/<id>/set

// ------------------------------- DEBUG ---------------------------------------
#if DEBUG_SERIALE
  #define DBG(...)   Serial.printf(__VA_ARGS__)
#else
  #define DBG(...)   do {} while (0)
#endif

// ------------------------------- OGGETTI -------------------------------------
WiFiClient       wifiClient;
PubSubClient     mqtt(wifiClient);
ESP8266WebServer web(80);

// ------------------------------- STATO ---------------------------------------
enum Modo : uint8_t { M_AUTO, M_MANUALE };
enum Fase : uint8_t { F_GIORNO, F_ACCESO, F_SPENTO, F_VERIFICA, F_CONFERMA };

Modo     modo = M_AUTO;
Fase     fase = F_GIORNO;
uint32_t faseTrascorsoMs     = 0;   // tempo passato nella fase ACCESO o SPENTO (fermo in verifica/conferma)
uint32_t verificaTrascorsoMs = 0;   // tempo acceso dall'ultima verifica
uint32_t faseInizioMs        = 0;   // inizio di VERIFICA o CONFERMA

bool     manualeAcceso = false;
uint32_t manualeInizioMs = 0;

// uscita fisica
bool     uscitaFisica = false;      // LED davvero accesi ora (anche durante i lampeggi)
uint32_t spentoDaMs   = 0;          // istante dell'ultimo spegnimento fisico
bool     assestato    = false;      // spenti da almeno 3 s (letture valide)
uint16_t dutyAttuale  = 0;
bool     lampeggi     = false;
uint32_t lampInizioMs = 0;

// fotoresistenza
uint16_t campioni[N_CAMPIONI];
uint8_t  nCampioni = 0, idxCampione = 0;
uint32_t ultimoCampioneMs = 0;
float    luceMedia   = 0;           // ultima media valida (%)
bool     haLettura   = false;       // almeno una media valida dall'avvio
uint32_t luceValidaMs = 0;          // istante dell'ultima media valida
bool     nuovaMedia  = false;       // c'e' una media nuova in questo giro del loop

// rilevatore buio/luce
bool     buio = false;
bool     buioInCorso = false, luceInCorso = false;
uint32_t buioDaMs = 0, luceDaMs = 0;

// salvataggio, connessioni, varie
bool     salvataggioPendente = false;
uint32_t ultimaModificaMs = 0;
uint32_t ultimoLoopMs = 0, ultimoStatoMs = 0, ultimaDiagMs = 0, ultimaLucePubblMs = 0;
uint32_t ultimoMqttTent = 0, mqttRitardo = MQTT_RIPROVA_MIN, ultimoWifiTent = 0;
bool     otaAvviato = false, wifiEraConnesso = false, mqttPrimoTent = true;
uint64_t uptimeMs = 0;
bool     riavvioRichiesto = false;
uint32_t riavvioMs = 0;

// cache di quello che e' stato pubblicato (si ripubblica solo se cambia)
String   cLed, cAuto, cFase, cMinuti, cBuio, cParam[N_PARAM];
float    luceUltimaPubbl = -100;

// ------------------------------- UTILITA' ------------------------------------
inline uint32_t minutiMs(float m) { return (uint32_t)(m + 0.5f) * 60000UL; }

float limitaParam(uint8_t i, float x) {
  const Param& p = PARAM[i];
  if (isnan(x)) x = p.predef;
  x = constrain(x, p.minimo, p.massimo);
  if (p.passo >= 1) x = roundf(x);
  else x = roundf(x * 10.0f) / 10.0f;               // un decimale
  return x;
}

String formatParam(uint8_t i) {
  char b[16];
  snprintf(b, sizeof(b), PARAM[i].passo >= 1 ? "%.0f" : "%.1f", imp.v[i]);
  return String(b);
}

float sogliaLuce() { return imp.v[P_SOGLIA] + imp.v[P_ISTERESI]; }

void resetRilevatore() { buioInCorso = false; luceInCorso = false; }

// stato dei LED che vede l'utente (senza i lampeggi)
bool ledVoluto() {
  if (modo == M_MANUALE) return manualeAcceso;
  return fase == F_ACCESO;
}

// stato per Home Assistant: durante la breve verifica (3 s) resta ON per non far "ballare" HA
bool ledPubblico() {
  return ledVoluto() || (modo == M_AUTO && fase == F_VERIFICA);
}

bool scadenzaManualeAttiva() {
  return modo == M_MANUALE && imp.automatico && imp.v[P_DURATA_MAN] >= 1;
}

// tempo rimanente in ms; false = nessuna scadenza
bool tempoRimanente(uint32_t ora, uint32_t& rim) {
  uint32_t tot, fatto;
  if (modo == M_MANUALE) {
    if (!scadenzaManualeAttiva()) return false;
    tot = minutiMs(imp.v[P_DURATA_MAN]); fatto = ora - manualeInizioMs;
  } else if (fase == F_GIORNO) {
    return false;
  } else if (fase == F_SPENTO) {
    tot = minutiMs(imp.v[P_MIN_SPENTO]); fatto = faseTrascorsoMs;
  } else {                                           // ACCESO, VERIFICA, CONFERMA (fase accesa ferma)
    tot = minutiMs(imp.v[P_MIN_ACCESO]); fatto = faseTrascorsoMs;
  }
  rim = fatto >= tot ? 0 : tot - fatto;
  return true;
}

const char* testoFase() {
  if (modo == M_MANUALE) return manualeAcceso ? "Manuale acceso" : "Manuale spento";
  switch (fase) {
    case F_ACCESO:   return "Acceso (carica)";
    case F_SPENTO:   return "Spento (pausa)";
    case F_VERIFICA: return "Verifica luce";
    case F_CONFERMA: return "Conferma luce";
    default:         return "Giorno (attesa buio)";
  }
}

const char* idFase() {
  if (modo == M_MANUALE) return manualeAcceso ? "manuale_acceso" : "manuale_spento";
  switch (fase) {
    case F_ACCESO:   return "acceso";
    case F_SPENTO:   return "spento";
    case F_VERIFICA: return "verifica";
    case F_CONFERMA: return "conferma";
    default:         return "giorno";
  }
}

// ------------------------------- SALVATAGGIO ---------------------------------
void impostazioniPredefinite() {
  for (uint8_t i = 0; i < N_PARAM; i++) imp.v[i] = PARAM[i].predef;
  imp.automatico = true;
}

void caricaImpostazioni() {
  impostazioniPredefinite();
  File f = LittleFS.open("/impostazioni.json", "r");
  if (f) {
    JsonDocument doc;
    if (deserializeJson(doc, f) == DeserializationError::Ok) {
      for (uint8_t i = 0; i < N_PARAM; i++)
        if (doc[PARAM[i].id].is<float>()) imp.v[i] = limitaParam(i, doc[PARAM[i].id].as<float>());
      if (doc["automatico"].is<bool>()) imp.automatico = doc["automatico"];
      DBG("Impostazioni caricate\n");
    } else {
      DBG("impostazioni.json non valido: valori predefiniti\n");
    }
    f.close();
  } else {
    DBG("Nessuna impostazione salvata: valori predefiniti\n");
  }
  impSalvate = imp;
}

bool impostazioniDiverse() {
  if (imp.automatico != impSalvate.automatico) return true;
  for (uint8_t i = 0; i < N_PARAM; i++) if (imp.v[i] != impSalvate.v[i]) return true;
  return false;
}

void salvaImpostazioni() {
  salvataggioPendente = false;
  if (!impostazioniDiverse()) return;               // tornati ai valori salvati: niente scrittura
  JsonDocument doc;
  for (uint8_t i = 0; i < N_PARAM; i++) doc[PARAM[i].id] = serialized(formatParam(i));   // "15.5", non 15.50000001
  doc["automatico"] = imp.automatico;
  File f = LittleFS.open("/impostazioni.json", "w");
  if (f) { serializeJson(doc, f); f.close(); impSalvate = imp; DBG("Impostazioni salvate\n"); }
  else DBG("Errore scrittura impostazioni\n");
}

void segnaModifica() {
  salvataggioPendente = true;
  ultimaModificaMs = millis();
}

// ------------------------------- USCITA LED ----------------------------------
void aggiornaUscita(uint32_t ora) {
  bool on;
  if (lampeggi && (uint32_t)(ora - lampInizioMs) >= 4 * LAMPEGGIO_MS) lampeggi = false;
  if (lampeggi) on = ((ora - lampInizioMs) / LAMPEGGIO_MS) % 2 == 0;
  else          on = ledVoluto();

  uint16_t duty = on ? (uint16_t)(imp.v[P_INTENSITA] * (PWM_RANGE / 100)) : 0;
  if (duty != dutyAttuale) {
    if (duty == 0) { analogWrite(PIN_LED, 0); digitalWrite(PIN_LED, LOW); }
    else analogWrite(PIN_LED, duty);                 // 1000 = sempre ALTO
    dutyAttuale = duty;
  }
  if (on != uscitaFisica) {
    uscitaFisica = on;
    if (!on) { spentoDaMs = ora; assestato = false; } // da qui si contano i 3 s di assestamento
  }
}

void avviaLampeggi(uint32_t ora) {
  lampeggi = true;
  lampInizioMs = ora;
}

// ------------------------------- FOTORESISTENZA ------------------------------
bool letturaValida(uint32_t ora) {
  if (uscitaFisica) return false;
  if (assestato) return true;                        // flag: nessun problema se resta spento > 49 giorni
  uint32_t spento = ora - spentoDaMs;
  if (spento >= ASSESTAMENTO_MS) { assestato = true; return true; }
  // durante la verifica si legge negli ultimi 500 ms dei 3 s di spegnimento
  return modo == M_AUTO && fase == F_VERIFICA && spento >= VERIFICA_MS - FINESTRA_MS;
}

void aggiornaRilevatore(uint32_t ora) {
  if (luceMedia < imp.v[P_SOGLIA]) {                 // buio
    luceInCorso = false;
    if (buio) { buioInCorso = false; return; }
    if (!buioInCorso) { buioInCorso = true; buioDaMs = ora; }
    else if (ora - buioDaMs >= TEMPO_BUIO_MS) { buio = true; buioInCorso = false; DBG("BUIO (%.1f %%)\n", luceMedia); }
  } else if (luceMedia > sogliaLuce()) {             // luce
    buioInCorso = false;
    if (!buio) { luceInCorso = false; return; }
    if (!luceInCorso) { luceInCorso = true; luceDaMs = ora; }
    else if (ora - luceDaMs >= TEMPO_LUCE_MS) { buio = false; luceInCorso = false; DBG("LUCE (%.1f %%)\n", luceMedia); }
  } else {                                           // nella fascia di isteresi: nessun conteggio
    buioInCorso = false; luceInCorso = false;
  }
}

void campiona(uint32_t ora) {
  nuovaMedia = false;
  if (ora - ultimoCampioneMs < CAMPIONE_MS) return;
  ultimoCampioneMs = ora;
  if (!letturaValida(ora)) {                         // LED accesi o appena spenti: letture scartate
    nCampioni = 0; idxCampione = 0;
    resetRilevatore();
    return;
  }
  campioni[idxCampione] = analogRead(PIN_LDR);
  idxCampione = (idxCampione + 1) % N_CAMPIONI;
  if (nCampioni < N_CAMPIONI) nCampioni++;
  if (nCampioni < N_CAMPIONI) return;
  uint32_t somma = 0;
  for (uint8_t i = 0; i < N_CAMPIONI; i++) somma += campioni[i];
  luceMedia = roundf((float)somma / N_CAMPIONI * 1000.0f / 1023.0f) / 10.0f;  // 0-100 %, un decimale
  haLettura = true;
  luceValidaMs = ora;
  nuovaMedia = true;
  aggiornaRilevatore(ora);
}

// ------------------------------- MACCHINA A STATI ----------------------------
void avviaAcceso(bool verificaSubito) {
  fase = F_ACCESO;
  faseTrascorsoMs = 0;
  verificaTrascorsoMs = verificaSubito ? minutiMs(imp.v[P_INTERVALLO]) : 0;
}

void vaiGiorno() {
  fase = F_GIORNO;
  faseTrascorsoMs = 0;
  verificaTrascorsoMs = 0;
  DBG("Fase: giorno\n");
}

void riprendiAcceso() {                              // dopo verifica/conferma: il tempo della fase non e' cambiato
  fase = F_ACCESO;
  verificaTrascorsoMs = 0;
}

// entra in AUTO (fine manuale, pressione lunga, pulsante Auto, switch Automatico)
void entraAuto(uint32_t ora) {
  modo = M_AUTO;
  if (buio) {
    // se ora non c'e' una lettura in corso a LED spenti (es. LED accesi a mano) il "buio" puo'
    // essere vecchio: si accende e si verifica subito la luce (3 s spenti)
    bool vecchio = !(letturaValida(ora) && nCampioni >= N_CAMPIONI);
    avviaAcceso(vecchio);
  } else {
    vaiGiorno();
  }
  DBG("Modo AUTO, fase %s\n", idFase());
}

void entraManuale(bool acceso, uint32_t ora) {
  modo = M_MANUALE;
  manualeAcceso = acceso;
  manualeInizioMs = ora;
  DBG("Manuale %s\n", acceso ? "ACCESO" : "SPENTO");
}

void gestisciAuto(uint32_t ora, uint32_t dt) {
  // fine del manuale a tempo
  if (scadenzaManualeAttiva() && (uint32_t)(ora - manualeInizioMs) >= minutiMs(imp.v[P_DURATA_MAN])) {
    DBG("Manuale scaduto\n");
    entraAuto(ora);
  }
  if (modo != M_AUTO) return;

  switch (fase) {
    case F_GIORNO:
      if (buio) { avviaAcceso(false); DBG("Fase: acceso\n"); }
      break;

    case F_ACCESO:
      if (!buio) { vaiGiorno(); break; }
      faseTrascorsoMs += dt;
      verificaTrascorsoMs += dt;
      if (faseTrascorsoMs >= minutiMs(imp.v[P_MIN_ACCESO])) {
        fase = F_SPENTO; faseTrascorsoMs = 0; DBG("Fase: spento\n");
      } else if (verificaTrascorsoMs >= minutiMs(imp.v[P_INTERVALLO])) {
        fase = F_VERIFICA; faseInizioMs = ora; DBG("Verifica luce\n");
      }
      break;

    case F_VERIFICA:
      // decide quando i LED sono spenti da 3 s e la media degli ultimi 500 ms e' pronta
      if (!uscitaFisica && (uint32_t)(ora - spentoDaMs) >= VERIFICA_MS && nCampioni >= N_CAMPIONI) {
        if (luceMedia > sogliaLuce()) { fase = F_CONFERMA; faseInizioMs = ora; DBG("Luce %.1f %%: conferma\n", luceMedia); }
        else { riprendiAcceso(); DBG("Ancora buio (%.1f %%): riaccendo\n", luceMedia); }
      } else if ((uint32_t)(ora - faseInizioMs) >= VERIFICA_MAX_MS) {
        riprendiAcceso();
      }
      break;

    case F_CONFERMA:
      if (!buio) { vaiGiorno(); break; }            // luce per 30 s: e' giorno
      if (nuovaMedia && luceMedia <= sogliaLuce()) { riprendiAcceso(); DBG("Conferma fallita: riprendo\n"); }
      else if ((uint32_t)(ora - faseInizioMs) >= CONFERMA_MAX_MS) riprendiAcceso();
      break;

    case F_SPENTO:
      if (!buio) { vaiGiorno(); break; }            // letture valide: la luce si vede anche qui
      faseTrascorsoMs += dt;
      if (faseTrascorsoMs >= minutiMs(imp.v[P_MIN_SPENTO])) { avviaAcceso(false); DBG("Fase: acceso\n"); }
      break;
  }
}

// ------------------------------- COMANDI (pulsante, web, MQTT) ---------------
void comandoAccendi(bool on) { entraManuale(on, millis()); }

void comandoAuto() {
  if (!imp.automatico) { imp.automatico = true; segnaModifica(); }
  if (modo != M_AUTO) entraAuto(millis());           // gia' in AUTO: il ciclo in corso non si azzera
}

void impostaAutomatico(bool on) {
  if (on == imp.automatico) { if (on && modo != M_AUTO) entraAuto(millis()); return; }
  imp.automatico = on;
  segnaModifica();
  if (on) entraAuto(millis());
  else entraManuale(ledVoluto(), millis());          // solo manuale, senza scadenza, LED come ora
}

// imposta un parametro (limitato); true se e' cambiato
bool impostaParam(uint8_t i, float x) {
  float n = limitaParam(i, x);
  if (n == imp.v[i]) return false;
  imp.v[i] = n;
  if (i == P_SOGLIA || i == P_ISTERESI) resetRilevatore();   // i conteggi di 30 s ripartono
  segnaModifica();
  DBG("%s = %s\n", PARAM[i].id, formatParam(i).c_str());
  return true;
}

int8_t indiceParam(const char* id) {
  for (uint8_t i = 0; i < N_PARAM; i++) if (strcmp(id, PARAM[i].id) == 0) return i;
  return -1;
}

void richiediRiavvio() {
  riavvioRichiesto = true;
  riavvioMs = millis();
}

void pubblicaStato(bool forza);

// ------------------------------- PULSANTE ------------------------------------
bool     pulsStabile = false, pulsGrezzo = false, lungaFatta = false;
uint32_t pulsCambio = 0, premutoDa = 0;

void gestisciPulsante(uint32_t ora) {
  bool grezzo = digitalRead(PIN_PULSANTE) == LOW;
  if (grezzo != pulsGrezzo) { pulsGrezzo = grezzo; pulsCambio = ora; }
  if (ora - pulsCambio >= DEBOUNCE_MS && grezzo != pulsStabile) {
    pulsStabile = grezzo;
    if (pulsStabile) { premutoDa = ora; lungaFatta = false; }
    else if (!lungaFatta) {                          // rilascio prima di 2 s: pressione breve
      comandoAccendi(!ledVoluto());
      pubblicaStato(false);
    }
  }
  if (pulsStabile && !lungaFatta && ora - premutoDa >= PRESSIONE_LUNGA_MS) {
    lungaFatta = true;                               // pressione lunga: subito AUTO con 2 lampeggi
    comandoAuto();
    avviaLampeggi(ora);
    pubblicaStato(false);
  }
}

// ------------------------------- MQTT: PUBBLICAZIONE -------------------------
void pubblicaSe(const char* topic, const String& val, String& cache, bool forza) {
  if (!forza && val == cache) return;
  if (mqtt.publish(topic, val.c_str(), true)) cache = val;
}

void pubblicaStato(bool forza) {
  if (!mqtt.connected()) return;
  uint32_t ora = millis();
  {
    JsonDocument doc;
    doc["state"]      = ledPubblico() ? "ON" : "OFF";
    doc["brightness"] = (int)imp.v[P_INTENSITA];    // scala 0-100 (brightness_scale)
    doc["color_mode"] = "brightness";
    String s; serializeJson(doc, s);
    pubblicaSe(T_LED_STATE, s, cLed, forza);
  }
  pubblicaSe(T_AUTO_ST, imp.automatico ? "ON" : "OFF", cAuto, forza);
  pubblicaSe(T_FASE, testoFase(), cFase, forza);
  uint32_t rim;
  String m = tempoRimanente(ora, rim) ? String((rim + 59999UL) / 60000UL) : String("None");  // None = sconosciuto in HA
  pubblicaSe(T_MINUTI, m, cMinuti, forza);
  pubblicaSe(T_BUIO, buio ? "ON" : "OFF", cBuio, forza);
  for (uint8_t i = 0; i < N_PARAM; i++) {
    if (!PARAM[i].numeroHA) continue;
    char t[64]; snprintf(t, sizeof(t), DEVICE_ID "/%s/state", PARAM[i].id);
    pubblicaSe(t, formatParam(i), cParam[i], forza);
  }
  if (haLettura && (forza || fabsf(luceMedia - luceUltimaPubbl) >= LUCE_DELTA ||
                    (ora - ultimaLucePubblMs >= LUCE_PUBBL_MS && luceMedia != luceUltimaPubbl))) {
    char b[12]; snprintf(b, sizeof(b), "%.1f", luceMedia);
    if (mqtt.publish(T_LUCE, b, true)) { luceUltimaPubbl = luceMedia; ultimaLucePubblMs = ora; }
  }
}

void pubblicaDiag() {
  if (!mqtt.connected()) return;
  mqtt.publish(T_RSSI, String(WiFi.RSSI()).c_str(), false);
  mqtt.publish(T_UPTIME, String((uint32_t)(uptimeMs / 1000ULL)).c_str(), false);
  mqtt.publish(T_IP, WiFi.localIP().toString().c_str(), true);
}

// ------------------------------- MQTT: DISCOVERY -----------------------------
void aggiungiDevice(JsonDocument& doc) {
  JsonObject d = doc["device"].to<JsonObject>();
  d["identifiers"][0] = DEVICE_ID;
  d["name"]           = DEVICE_NAME;
  d["model"]          = DEVICE_MODEL;
  d["manufacturer"]   = "Massi";
  d["sw_version"]     = FW_VERSION;
  d["configuration_url"] = String("http://") + WiFi.localIP().toString() + "/";
  doc["availability_topic"] = T_STATUS;
}

void inviaConfig(const char* componente, const char* oggetto, JsonDocument& doc) {
  aggiungiDevice(doc);
  char topic[96];
  snprintf(topic, sizeof(topic), DISCOVERY_PREFIX "/%s/" DEVICE_ID "/%s/config", componente, oggetto);
  String out;
  serializeJson(doc, out);
  bool ok = mqtt.publish(topic, (const uint8_t*)out.c_str(), out.length(), true);
  DBG("Discovery %s (%u byte): %s\n", topic, out.length(), ok ? "ok" : "ERRORE");
  (void)ok;
}

void pubblicaDiscovery() {
  { // luce LED UV (schema JSON, solo on/off + luminosita' 0-100 = intensita')
    JsonDocument doc;
    doc["name"]          = "LED UV";
    doc["unique_id"]     = DEVICE_ID "_led";
    doc["schema"]        = "json";
    doc["command_topic"] = T_LED_SET;
    doc["state_topic"]   = T_LED_STATE;
    doc["brightness"]    = true;
    doc["brightness_scale"] = 100;
    doc["supported_color_modes"][0] = "brightness";
    doc["icon"]          = "mdi:led-on";
    inviaConfig("light", "led", doc);
  }
  { // switch Automatico
    JsonDocument doc;
    doc["name"]          = "Automatico";
    doc["unique_id"]     = DEVICE_ID "_automatico";
    doc["command_topic"] = T_AUTO_SET;
    doc["state_topic"]   = T_AUTO_ST;
    doc["icon"]          = "mdi:theme-light-dark";
    inviaConfig("switch", "automatico", doc);
  }
  for (uint8_t i = 0; i < N_PARAM; i++) {           // number dei parametri
    if (!PARAM[i].numeroHA) continue;
    JsonDocument doc;
    char t[64];
    doc["name"]      = PARAM[i].nome;
    doc["unique_id"] = String(DEVICE_ID "_") + PARAM[i].id;
    snprintf(t, sizeof(t), DEVICE_ID "/%s/set", PARAM[i].id);   doc["command_topic"] = t;
    snprintf(t, sizeof(t), DEVICE_ID "/%s/state", PARAM[i].id); doc["state_topic"]   = t;
    doc["min"]  = PARAM[i].minimo;
    doc["max"]  = PARAM[i].massimo;
    doc["step"] = serialized(PARAM[i].passo >= 1 ? "1" : "0.1");
    doc["mode"] = "box";
    doc["unit_of_measurement"] = PARAM[i].unita;
    doc["icon"] = PARAM[i].icona;
    doc["entity_category"] = "config";
    inviaConfig("number", PARAM[i].id, doc);
  }
  { // sensori
    JsonDocument doc;
    doc["name"] = "Luce"; doc["unique_id"] = DEVICE_ID "_luce"; doc["state_topic"] = T_LUCE;
    doc["unit_of_measurement"] = "%"; doc["state_class"] = "measurement";
    doc["suggested_display_precision"] = 1; doc["icon"] = "mdi:brightness-6";
    inviaConfig("sensor", "luce", doc);
  }
  {
    JsonDocument doc;
    doc["name"] = "Fase"; doc["unique_id"] = DEVICE_ID "_fase"; doc["state_topic"] = T_FASE;
    doc["icon"] = "mdi:state-machine";
    inviaConfig("sensor", "fase", doc);
  }
  {
    JsonDocument doc;
    doc["name"] = "Minuti rimanenti"; doc["unique_id"] = DEVICE_ID "_minuti_rimanenti"; doc["state_topic"] = T_MINUTI;
    doc["unit_of_measurement"] = "min"; doc["device_class"] = "duration"; doc["icon"] = "mdi:timer-sand";
    inviaConfig("sensor", "minuti_rimanenti", doc);
  }
  {
    JsonDocument doc;
    doc["name"] = "Buio"; doc["unique_id"] = DEVICE_ID "_buio"; doc["state_topic"] = T_BUIO;
    doc["payload_on"] = "ON"; doc["payload_off"] = "OFF"; doc["icon"] = "mdi:weather-night";
    inviaConfig("binary_sensor", "buio", doc);
  }
  struct Diag { const char* id; const char* nome; const char* topic; const char* unita; const char* classe; const char* sc; const char* icona; };
  const Diag diag[] = {
    { "rssi",   "Segnale WiFi", T_RSSI,   "dBm",   "signal_strength", "measurement",      "mdi:wifi" },
    { "uptime", "Uptime",       T_UPTIME, "s",     "duration",        "total_increasing", "mdi:timer-outline" },
    { "ip",     "Indirizzo IP", T_IP,     nullptr, nullptr,           nullptr,            "mdi:ip-network" },
  };
  for (const Diag& s : diag) {
    JsonDocument doc;
    doc["name"] = s.nome; doc["unique_id"] = String(DEVICE_ID "_") + s.id; doc["state_topic"] = s.topic;
    doc["entity_category"] = "diagnostic"; doc["icon"] = s.icona;
    if (s.unita)  doc["unit_of_measurement"] = s.unita;
    if (s.classe) doc["device_class"] = s.classe;
    if (s.sc)     doc["state_class"] = s.sc;
    inviaConfig("sensor", s.id, doc);
  }
  { // pulsante riavvio
    JsonDocument doc;
    doc["name"] = "Riavvia"; doc["unique_id"] = DEVICE_ID "_riavvio"; doc["command_topic"] = T_RIAVVIO;
    doc["payload_press"] = "PRESS"; doc["device_class"] = "restart"; doc["entity_category"] = "config";
    inviaConfig("button", "riavvio", doc);
  }
}

// ------------------------------- MQTT: COMANDI -------------------------------
bool payloadUguale(const byte* p, unsigned int len, const char* s) {
  return len == strlen(s) && memcmp(p, s, len) == 0;
}

void callbackMqtt(char* topic, byte* payload, unsigned int len) {
  DBG("MQTT <- %s\n", topic);
  if (strcmp(topic, T_LED_SET) == 0) {               // come il pulsante: manuale (con scadenza se AUTO attivo)
    JsonDocument doc;
    if (deserializeJson(doc, payload, len) != DeserializationError::Ok) { DBG("JSON non valido\n"); return; }
    if (doc["brightness"].is<float>()) impostaParam(P_INTENSITA, doc["brightness"].as<float>());
    if (doc["state"].is<const char*>()) comandoAccendi(strcmp(doc["state"], "ON") == 0);
    pubblicaStato(true);
    return;
  }
  if (strcmp(topic, T_AUTO_SET) == 0) {
    impostaAutomatico(payloadUguale(payload, len, "ON"));
    pubblicaStato(true);
    return;
  }
  if (strcmp(topic, T_RIAVVIO) == 0) { richiediRiavvio(); return; }
  if (strcmp(topic, T_HA_STATUS) == 0) {             // Home Assistant riavviato: ripubblica tutto
    if (payloadUguale(payload, len, "online")) { pubblicaDiscovery(); pubblicaStato(true); pubblicaDiag(); }
    return;
  }
  for (uint8_t i = 0; i < N_PARAM; i++) {
    if (!PARAM[i].numeroHA) continue;
    char t[64]; snprintf(t, sizeof(t), DEVICE_ID "/%s/set", PARAM[i].id);
    if (strcmp(topic, t) == 0) {
      char b[16]; unsigned int n = len < sizeof(b) - 1 ? len : sizeof(b) - 1;
      memcpy(b, payload, n); b[n] = 0;
      char* fine; float x = strtof(b, &fine);
      if (fine != b) impostaParam(i, x);
      pubblicaStato(true);                           // HA riallineato anche se il valore e' stato limitato
      return;
    }
  }
}

// ------------------------------- PAGINA WEB ----------------------------------
void webPagina() {
  web.sendHeader("Cache-Control", "no-cache");
  web.send_P(200, "text/html; charset=utf-8", PAGINA_HTML);
}

void webStato() {
  uint32_t ora = millis();
  JsonDocument doc;
  doc["led"]        = ledVoluto();
  doc["led_fisico"] = uscitaFisica;
  doc["modo"]       = modo == M_AUTO ? "Automatico" : "Manuale";
  doc["automatico"] = imp.automatico;
  doc["fase"]       = testoFase();
  doc["fase_id"]    = idFase();
  uint32_t rim;
  if (tempoRimanente(ora, rim)) doc["rimanente_s"] = (rim + 999UL) / 1000UL;
  else doc["rimanente_s"] = nullptr;
  if (haLettura) {
    doc["luce"]   = serialized(String(luceMedia, 1));
    doc["luce_eta_s"] = (uint32_t)(ora - luceValidaMs) / 1000UL;
  } else {
    doc["luce"] = nullptr;
  }
  doc["luce_live"]  = letturaValida(ora) && nCampioni >= N_CAMPIONI;   // lettura in corso a LED spenti
  doc["buio"]       = buio;
  JsonArray pa = doc["parametri"].to<JsonArray>();
  for (uint8_t i = 0; i < N_PARAM; i++) {
    JsonObject o = pa.add<JsonObject>();
    o["id"] = PARAM[i].id; o["nome"] = PARAM[i].nome; o["min"] = PARAM[i].minimo; o["max"] = PARAM[i].massimo;
    o["passo"] = serialized(PARAM[i].passo >= 1 ? "1" : "0.1"); o["unita"] = PARAM[i].unita;
    o["valore"] = serialized(formatParam(i));
  }
  doc["wifi"]     = WiFi.status() == WL_CONNECTED;
  doc["rssi"]     = WiFi.RSSI();
  doc["ip"]       = WiFi.localIP().toString();
  doc["mqtt"]     = mqtt.connected();
  doc["host"]     = HOSTNAME;
  doc["uptime"]   = (uint32_t)(uptimeMs / 1000ULL);
  doc["versione"] = FW_VERSION;
  String out;
  serializeJson(doc, out);
  web.sendHeader("Cache-Control", "no-cache");
  web.send(200, "application/json", out);
}

bool leggiCorpo(JsonDocument& in) {
  if (!web.hasArg("plain")) { web.send(400, "application/json", "{\"errore\":\"corpo JSON mancante\"}"); return false; }
  if (deserializeJson(in, web.arg("plain")) != DeserializationError::Ok) {
    web.send(400, "application/json", "{\"errore\":\"JSON non valido\"}"); return false;
  }
  return true;
}

// POST /api/imposta  {"soglia":15.5,"isteresi":5,"minuti_acceso":60,...,"automatico":true,"soglia_da_luce":true}
void webImposta() {
  JsonDocument in;
  if (!leggiCorpo(in)) return;
  for (uint8_t i = 0; i < N_PARAM; i++)
    if (in[PARAM[i].id].is<float>()) impostaParam(i, in[PARAM[i].id].as<float>());
  if (in["soglia_da_luce"] == true) {
    if (!haLettura) { web.send(409, "application/json", "{\"errore\":\"nessuna lettura valida della luce\"}"); return; }
    impostaParam(P_SOGLIA, luceMedia);
  }
  if (in["automatico"].is<bool>()) impostaAutomatico(in["automatico"].as<bool>());
  pubblicaStato(false);
  webStato();
}

// POST /api/comando  {"comando":"accendi"|"spegni"|"auto"|"riavvia"}
void webComando() {
  JsonDocument in;
  if (!leggiCorpo(in)) return;
  const char* c = in["comando"] | "";
  if      (strcmp(c, "accendi") == 0) comandoAccendi(true);
  else if (strcmp(c, "spegni")  == 0) comandoAccendi(false);
  else if (strcmp(c, "auto")    == 0) comandoAuto();
  else if (strcmp(c, "riavvia") == 0) richiediRiavvio();
  else { web.send(400, "application/json", "{\"errore\":\"comando sconosciuto\"}"); return; }
  pubblicaStato(false);
  webStato();
}

void avviaWeb() {
  web.on("/", HTTP_GET, webPagina);
  web.on("/api/stato", HTTP_GET, webStato);
  web.on("/api/imposta", HTTP_POST, webImposta);
  web.on("/api/comando", HTTP_POST, webComando);
  web.onNotFound([]() { web.send(404, "text/plain; charset=utf-8", "Pagina non trovata"); });
  web.begin();
}

// ------------------------------- CONNESSIONI ---------------------------------
void gestisciWifi(uint32_t ora) {
  bool conn = WiFi.status() == WL_CONNECTED;
  if (conn && !wifiEraConnesso) {
    DBG("WiFi connesso, IP %s, RSSI %d\n", WiFi.localIP().toString().c_str(), WiFi.RSSI());
    if (!otaAvviato) {
      ArduinoOTA.begin();                            // avvia anche mDNS: giardino-zen.local
      MDNS.addService("http", "tcp", 80);
      otaAvviato = true;
    }
    mqttPrimoTent = true;
    mqttRitardo = MQTT_RIPROVA_MIN;
  }
  if (!conn && wifiEraConnesso) { DBG("WiFi perso\n"); ultimoWifiTent = ora; }
  wifiEraConnesso = conn;
  if (!conn && ora - ultimoWifiTent >= WIFI_RIPROVA_MS) {  // l'auto-riconnessione non basta: riparti
    ultimoWifiTent = ora;
    DBG("Riprovo il WiFi\n");
    WiFi.disconnect();
    WiFi.begin(WIFI_SSID, WIFI_PASS);
  }
}

void gestisciMqtt(uint32_t ora) {
  if (WiFi.status() != WL_CONNECTED) return;
  if (mqtt.connected()) { mqtt.loop(); return; }
  if (!mqttPrimoTent && ora - ultimoMqttTent < mqttRitardo) return;
  mqttPrimoTent = false;
  ultimoMqttTent = ora;
  DBG("Connessione MQTT a %s... ", MQTT_HOST);
  if (mqtt.connect(DEVICE_ID, MQTT_USER, MQTT_PASS, T_STATUS, 0, true, "offline")) {
    DBG("ok\n");
    mqttRitardo = MQTT_RIPROVA_MIN;
    mqtt.publish(T_STATUS, "online", true);
    mqtt.subscribe(T_LED_SET);
    mqtt.subscribe(T_AUTO_SET);
    mqtt.subscribe(T_RIAVVIO);
    mqtt.subscribe(T_HA_STATUS);
    for (uint8_t i = 0; i < N_PARAM; i++) {
      if (!PARAM[i].numeroHA) continue;
      char t[64]; snprintf(t, sizeof(t), DEVICE_ID "/%s/set", PARAM[i].id);
      mqtt.subscribe(t);
    }
    pubblicaDiscovery();
    pubblicaStato(true);
    pubblicaDiag();
  } else {
    DBG("errore %d, riprovo tra %lu s\n", mqtt.state(), (unsigned long)(mqttRitardo / 1000));
    mqttRitardo = mqttRitardo * 2 > MQTT_RIPROVA_MAX ? MQTT_RIPROVA_MAX : mqttRitardo * 2;
  }
}

// ------------------------------- SETUP / LOOP --------------------------------
void setup() {
  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_LED, LOW);                        // LED UV spenti subito
  pinMode(PIN_PULSANTE, INPUT_PULLUP);
  analogWriteFreq(PWM_FREQ_HZ);
  analogWriteRange(PWM_RANGE);

#if DEBUG_SERIALE
  Serial.begin(115200);
  delay(20);
  DBG("\n\nGiardino Zen %s\n", FW_VERSION);
#endif

  if (!LittleFS.begin()) { DBG("LittleFS non disponibile: valori predefiniti\n"); impostazioniPredefinite(); impSalvate = imp; }
  else caricaImpostazioni();

  uint32_t ora = millis();
  spentoDaMs = ora;                                  // le prime letture valide dopo 3 s
  ultimoLoopMs = ora;
  if (imp.automatico) { modo = M_AUTO; vaiGiorno(); }
  else entraManuale(false, ora);

  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.hostname(HOSTNAME);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASS);                  // non bloccante
  ultimoWifiTent = ora;

  ArduinoOTA.setHostname(HOSTNAME);
  ArduinoOTA.setPassword(OTA_PASS);
  ArduinoOTA.onStart([]() {
    analogWrite(PIN_LED, 0); digitalWrite(PIN_LED, LOW);
    if (salvataggioPendente) salvaImpostazioni();
    LittleFS.end();
  });
  ArduinoOTA.onError([](ota_error_t e) { DBG("OTA errore %u\n", e); (void)e; });

  wifiClient.setTimeout(1500);
  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  mqtt.setCallback(callbackMqtt);
  mqtt.setBufferSize(1024);                          // config discovery fino a ~600 byte
  mqtt.setKeepAlive(30);
  mqtt.setSocketTimeout(2);
  avviaWeb();
}

void loop() {
  uint32_t ora = millis();
  uint32_t dt = ora - ultimoLoopMs;                  // differenza senza segno: ok con l'overflow
  ultimoLoopMs = ora;
  uptimeMs += dt;

  gestisciWifi(ora);
  if (otaAvviato) ArduinoOTA.handle();
  gestisciMqtt(ora);
  web.handleClient();

  ora = millis();
  gestisciPulsante(ora);
  campiona(ora);
  gestisciAuto(ora, dt);
  aggiornaUscita(ora);

  if (salvataggioPendente && ora - ultimaModificaMs >= SALVA_RITARDO_MS) salvaImpostazioni();
  if (ora - ultimoStatoMs >= STATO_MS) { ultimoStatoMs = ora; pubblicaStato(false); }
  if (ora - ultimaDiagMs >= DIAG_MS) { ultimaDiagMs = ora; pubblicaDiag(); }
  if (riavvioRichiesto && ora - riavvioMs >= 500) {
    analogWrite(PIN_LED, 0); digitalWrite(PIN_LED, LOW);
    if (salvataggioPendente) salvaImpostazioni();
    if (mqtt.connected()) { mqtt.publish(T_STATUS, "offline", true); mqtt.disconnect(); }
    delay(100);
    ESP.restart();
  }
}
