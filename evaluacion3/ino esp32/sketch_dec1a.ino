#define ENABLE_USER_AUTH
#define ENABLE_DATABASE

#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <FirebaseClient.h>
#include <ArduinoJson.h>
#include <Preferences.h>

// ==========================================
// CONFIGURACION WIFI
// ==========================================

#define WIFI_SSID "A55 de Marks"
#define WIFI_PASSWORD "123456789"

// ==========================================
// CONFIGURACION FIREBASE
// ==========================================

#define API_KEY "AIzaSyDWEFPNtZsy7isR7HTmO-82SzNkv_2Yczk"
#define USER_EMAIL "esp32@ventanas.cl"
#define USER_PASSWORD "Esp322026!"

#define DATABASE_URL "https://control-de-ventanas-81dc6-default-rtdb.firebaseio.com"

#define CONTROL_PATH "/control/ventana01"
#define TELEMETRY_PATH "/telemetry/ventana01"

// ==========================================
// OBJETOS FIREBASE
// ==========================================

WiFiClientSecure ssl_client;

using AsyncClient = AsyncClientClass;

AsyncClient aClient(ssl_client);

UserAuth user_auth(
  API_KEY,
  USER_EMAIL,
  USER_PASSWORD
);

FirebaseApp app;
RealtimeDatabase Database;

// ==========================================
// MEMORIA NVS
// ==========================================

Preferences memoria;

// ==========================================
// COMUNICACION ARDUINO UNO
// ==========================================

HardwareSerial Arduino(2);

String bufferArduino = "";

float temperatura = 0;
float humedad = 0;

bool ventanaAbierta = false;
bool datosRecibidos = false;

// ==========================================
// CONFIGURACION DEL SISTEMA
// ==========================================

String modo = "automatico";

bool ordenAbrir = false;

float umbral = 28.0;

bool firebaseIniciado = false;

unsigned long ultimaMedicion = 0;
unsigned long ultimaSubida = 0;
unsigned long ultimaConsulta = 0;
unsigned long ultimaConexion = 0;
unsigned long ultimaOrden = 0;

// ==========================================
// CONFIGURACION INICIAL
// ==========================================

void setup() {

  Serial.begin(115200);

  Arduino.begin(
    9600,
    SERIAL_8N1,
    16,
    17
  );

  Serial.println();
  Serial.println("CONTROL DE VENTANAS");
  Serial.println("ESP32 iniciado");

  // Recuperar configuraciones guardadas

  cargarConfiguracion();

  // Iniciar WiFi sin bloquear el programa

  WiFi.mode(WIFI_STA);

  WiFi.setAutoReconnect(true);

  WiFi.begin(
    WIFI_SSID,
    WIFI_PASSWORD
  );

  Serial.println("Conectando a WiFi...");

  // Solo para pruebas de laboratorio.
  // En produccion validar certificado TLS.

  ssl_client.setInsecure();
}

// ==========================================
// CICLO PRINCIPAL
// ==========================================

void loop() {

  recibirArduino();

  comprobarWiFi();

  // Control local incluso sin Internet

  if (millis() - ultimaOrden >= 3000) {

    ultimaOrden = millis();

    aplicarConfiguracion();
  }

  if (firebaseIniciado) {

    app.loop();
  }

  if (WiFi.status() != WL_CONNECTED) {
    return;
  }

  if (!firebaseIniciado || !app.ready()) {
    return;
  }

  // Consultar configuracion de Firebase

  if (millis() - ultimaConsulta >= 3000) {

    ultimaConsulta = millis();

    consultarControl();
  }

  // Enviar mediciones a Firebase

  if (millis() - ultimaSubida >= 5000) {

    ultimaSubida = millis();

    if (datosRecibidos) {

      enviarFirebase();
    }
  }
}

// ==========================================
// CONEXION WIFI Y FIREBASE
// ==========================================

void comprobarWiFi() {

  if (WiFi.status() == WL_CONNECTED) {

    if (!firebaseIniciado) {

      Serial.println("WiFi conectado");

      Serial.print("IP: ");
      Serial.println(WiFi.localIP());

      Serial.println("Conectando a Firebase...");

      initializeApp(
        aClient,
        app,
        getAuth(user_auth),
        resultadoAutenticacion,
        "auth"
      );

      app.getApp<RealtimeDatabase>(Database);

      Database.url(DATABASE_URL);

      firebaseIniciado = true;
    }

    return;
  }

  // Intentar reconexion cada 15 segundos

  if (millis() - ultimaConexion >= 15000) {

    ultimaConexion = millis();

    Serial.println("WiFi desconectado");
    Serial.println("Usando configuracion local");
    Serial.println("Intentando reconectar...");

    WiFi.reconnect();
  }
}

// ==========================================
// RESULTADO DE AUTENTICACION
// ==========================================

void resultadoAutenticacion(AsyncResult &resultado) {

  if (!resultado.isResult()) {
    return;
  }

  if (resultado.isError()) {

    Serial.print("Error Firebase: ");

    Serial.println(
      resultado.error().message()
    );
  }

  if (resultado.isEvent()) {

    Serial.println(
      resultado.eventLog().message()
    );
  }
}

// ==========================================
// GUARDAR CONFIGURACION EN NVS
// ==========================================

void guardarConfiguracion() {

  if (!memoria.begin("ventana", false)) {

    Serial.println("Error al abrir memoria NVS");

    return;
  }

  bool correcto =
    memoria.putString("modo", modo) > 0;

  correcto =
    (memoria.putFloat("umbral", umbral) > 0)
    && correcto;

  correcto =
    (memoria.putBool("abrir", ordenAbrir) > 0)
    && correcto;

  memoria.end();

  if (correcto) {

    Serial.println("Configuracion guardada en NVS");

  } else {

    Serial.println("Error al guardar configuracion");
  }

  mostrarConfiguracion();
}

// ==========================================
// RECUPERAR CONFIGURACION NVS
// ==========================================

void cargarConfiguracion() {

  if (memoria.begin("ventana", true)) {

    modo = memoria.getString(
      "modo",
      "automatico"
    );

    umbral = memoria.getFloat(
      "umbral",
      28.0
    );

    ordenAbrir = memoria.getBool(
      "abrir",
      false
    );

    memoria.end();
  }

  // Validar configuraciones recuperadas

  if (modo != "manual" &&
      modo != "automatico") {

    modo = "automatico";
  }

  if (!isfinite(umbral) ||
      umbral < 18 ||
      umbral > 40) {

    umbral = 28.0;
  }

  Serial.println("Configuracion inicial cargada");

  mostrarConfiguracion();
}

// ==========================================
// MOSTRAR CONFIGURACION
// ==========================================

void mostrarConfiguracion() {

  Serial.print("Modo: ");
  Serial.println(modo);

  Serial.print("Temperatura limite: ");
  Serial.println(umbral);

  Serial.print("Orden manual: ");

  Serial.println(
    ordenAbrir ? "ABRIR" : "CERRAR"
  );
}

// ==========================================
// RECIBIR DATOS DEL ARDUINO
// ==========================================

void recibirArduino() {

  while (Arduino.available()) {

    char c = Arduino.read();

    if (c == '\n') {

      bufferArduino.trim();

      procesarDatos(bufferArduino);

      bufferArduino = "";

    } else if (c != '\r') {

      if (bufferArduino.length() < 100) {

        bufferArduino += c;
      }
    }
  }
}

// ==========================================
// PROCESAR MEDICIONES
// ==========================================

void procesarDatos(String datos) {

  float temp;
  float hum;
  int estado;

  int resultado = sscanf(
    datos.c_str(),
    "%f,%f,%d",
    &temp,
    &hum,
    &estado
  );

  if (resultado == 3 &&
      isfinite(temp) &&
      isfinite(hum) &&
      hum >= 0 &&
      hum <= 100 &&
      (estado == 0 || estado == 1)) {

    temperatura = temp;
    humedad = hum;

    ventanaAbierta = estado == 1;

    datosRecibidos = true;

    ultimaMedicion = millis();

    Serial.print("Temperatura: ");
    Serial.println(temperatura);

    Serial.print("Humedad: ");
    Serial.println(humedad);

    Serial.print("Ventana: ");

    Serial.println(
      ventanaAbierta ? "ABIERTA" : "CERRADA"
    );

  } else {

    Serial.println(datos);
  }
}

// ==========================================
// APLICAR CONFIGURACION AL ARDUINO
// ==========================================

void aplicarConfiguracion() {

  // No controlar usando mediciones antiguas

  if (!datosRecibidos ||
      millis() - ultimaMedicion >= 15000) {

    return;
  }

  bool abrirVentana = ventanaAbierta;

  // MODO MANUAL

  if (modo == "manual") {

    abrirVentana = ordenAbrir;
  }

  // MODO AUTOMATICO POR TEMPERATURA

  else {

    if (temperatura >= umbral) {

      abrirVentana = true;

    } else if (temperatura <= umbral - 1.0) {

      abrirVentana = false;
    }
  }

  // Las ordenes ABRIR/CERRAR mantienen
  // al Arduino como actuador del ESP32.

  if (abrirVentana) {

    Arduino.println("ABRIR");

  } else {

    Arduino.println("CERRAR");
  }

  if (abrirVentana != ventanaAbierta) {

    Serial.print("Orden local: ");

    Serial.println(
      abrirVentana ? "ABRIR" : "CERRAR"
    );
  }
}

// ==========================================
// ENVIAR MEDICIONES A FIREBASE
// ==========================================

void enviarFirebase() {

  bool dispositivoOnline =
    millis() - ultimaMedicion < 15000;

  if (!dispositivoOnline) {

    bool correcto = Database.set<bool>(
      aClient,
      TELEMETRY_PATH "/online",
      false
    );

    if (!correcto) {

      Serial.println(
        aClient.lastError().message()
      );
    }

    return;
  }

  JsonDocument doc;

  doc["tempC"] = temperatura;

  doc["humidityPct"] = humedad;

  doc["isWindowOpen"] = ventanaAbierta;

  doc["online"] = true;

  doc["timestamp"][".sv"] = "timestamp";

  String json;

  serializeJson(doc, json);

  bool correcto = Database.set<object_t>(
    aClient,
    TELEMETRY_PATH,
    object_t(json.c_str())
  );

  if (correcto) {

    Serial.println(
      "Mediciones enviadas a Firebase"
    );

  } else {

    Serial.print("Error al enviar: ");

    Serial.println(
      aClient.lastError().message()
    );
  }
}

// ==========================================
// LEER CONFIGURACION DESDE FIREBASE
// ==========================================

void consultarControl() {

  String respuesta = Database.get<String>(
    aClient,
    CONTROL_PATH
  );

  if (aClient.lastError().code() != 0) {

    Serial.print("Error al consultar Firebase: ");

    Serial.println(
      aClient.lastError().message()
    );

    return;
  }

  JsonDocument doc;

  DeserializationError error =
    deserializeJson(doc, respuesta);

  if (error || !doc.is<JsonObject>()) {

    Serial.println(
      "Sin configuracion valida en Firebase"
    );

    return;
  }

  String nuevoModo = doc["mode"] | "";

  if (!doc["openCommand"].is<bool>() ||
      !doc["thresholdTempC"].is<float>()) {

    return;
  }

  bool nuevaOrden = doc["openCommand"].as<bool>();

  float nuevoUmbral =
    doc["thresholdTempC"].as<float>();

  // Validar valores recibidos

  if (nuevoModo != "manual" &&
      nuevoModo != "automatico") {

    return;
  }

  if (!isfinite(nuevoUmbral) ||
      nuevoUmbral < 18 ||
      nuevoUmbral > 40) {

    return;
  }

  // Comprobar si cambio la configuracion

  bool cambio =
    nuevoModo != modo ||
    nuevaOrden != ordenAbrir ||
    nuevoUmbral != umbral;

  if (cambio) {

    modo = nuevoModo;

    ordenAbrir = nuevaOrden;

    umbral = nuevoUmbral;

    Serial.println(
      "Nueva configuracion desde Firebase"
    );

    // Guardar solo cuando hay cambios

    guardarConfiguracion();

    // Aplicar inmediatamente

    aplicarConfiguracion();
  }
}