#include <Servo.h>
#include <DHT.h>
#include <SoftwareSerial.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>

// DEFINICION DE PINES

const int PIN_DHT = 2;
const int PIN_SERVO = 9;
const int DIRECCION_LCD = 0x27;

DHT dht(PIN_DHT, DHT11);
Servo servoVentana;
LiquidCrystal_I2C lcd(DIRECCION_LCD, 16, 2);

// Comunicacion con ESP32
SoftwareSerial esp32(10, 11);

// PARAMETROS DEL SISTEMA

const float UMBRAL_CERRAR = 50.0;
const float UMBRAL_ABRIR = 40.0;

const int ANGULO_ABIERTA = 90;
const int ANGULO_CERRADA = 0;

const unsigned long RETARDO_LECTURA = 2000;

bool ventanaAbierta = true;
bool modoManual = false;

unsigned long ultimaLectura = 0;

float ultimaTemperatura = NAN;
float ultimaHumedad = NAN;

String bufferSerial = "";
String bufferESP32 = "";

// CONFIGURACION INICIAL

void setup() {

  Serial.begin(9600);
  esp32.begin(9600);

  dht.begin();

  lcd.init();
  lcd.backlight();

  servoVentana.attach(PIN_SERVO);
  servoVentana.write(ANGULO_ABIERTA);

  lcd.setCursor(0, 0);
  lcd.print("Control Ventanas");

  lcd.setCursor(0, 1);
  lcd.print("Iniciando...");

  Serial.println("Arduino UNO iniciado");
  Serial.println("Comunicacion ESP32 lista");

  delay(2000);
  lcd.clear();
}

// CICLO PRINCIPAL

void loop() {

  leerComandosSerial();
  leerComandosESP32();

  if (millis() - ultimaLectura >= RETARDO_LECTURA) {

    ultimaLectura = millis();

    float humedad = dht.readHumidity();
    float temperatura = dht.readTemperature();

    if (isnan(humedad) || isnan(temperatura)) {

      Serial.println("Error DHT11");

      lcd.setCursor(0, 0);
      lcd.print("Error sensor    ");

      lcd.setCursor(0, 1);
      lcd.print("Reintentando... ");

      return;
    }

    ultimaTemperatura = temperatura;
    ultimaHumedad = humedad;

    // MODO AUTOMATICO POR HUMEDAD

    if (!modoManual) {

      if (humedad >= UMBRAL_CERRAR && ventanaAbierta) {
        cerrarVentana();
      }

      else if (humedad <= UMBRAL_ABRIR && !ventanaAbierta) {
        abrirVentana();
      }
    }

    mostrarEnLCD(humedad, temperatura);
    enviarDatos(humedad, temperatura);
  }
}

// CERRAR VENTANA

void cerrarVentana() {

  servoVentana.write(ANGULO_CERRADA);
  ventanaAbierta = false;

  Serial.println("Ventana cerrada");
}

// ABRIR VENTANA

void abrirVentana() {

  servoVentana.write(ANGULO_ABIERTA);
  ventanaAbierta = true;

  Serial.println("Ventana abierta");
}

// MOSTRAR DATOS EN PANTALLA

void mostrarEnLCD(float humedad, float temperatura) {

  lcd.setCursor(0, 0);
  lcd.print("                ");
  lcd.setCursor(0, 0);

  lcd.print("H:");
  lcd.print(humedad, 1);
  lcd.print("% T:");
  lcd.print(temperatura, 1);
  lcd.print("C");

  lcd.setCursor(0, 1);

  if (ventanaAbierta) {
    lcd.print("Vent: ABIERTA   ");
  } else {
    lcd.print("Vent: CERRADA   ");
  }
}

// ENVIAR DATOS AL ESP32

void enviarDatos(float humedad, float temperatura) {

  Serial.print("Temperatura: ");
  Serial.print(temperatura);
  Serial.println(" C");

  Serial.print("Humedad: ");
  Serial.print(humedad);
  Serial.println(" %");

  Serial.print("Ventana: ");
  Serial.println(ventanaAbierta ? "Abierta" : "Cerrada");

  Serial.print("Modo: ");
  Serial.println(modoManual ? "Manual" : "Automatico");

  Serial.println("----------------------");

  // Formato: temperatura,humedad,estado

  esp32.print(temperatura);
  esp32.print(",");

  esp32.print(humedad);
  esp32.print(",");

  esp32.println(ventanaAbierta ? 1 : 0);
}

// RECIBIR COMANDOS DESDE EL COMPUTADOR

void leerComandosSerial() {

  while (Serial.available()) {

    char c = Serial.read();

    if (c == '\n' || c == '\r') {

      if (bufferSerial.length() > 0) {

        procesarComando(bufferSerial, Serial);
        bufferSerial = "";
      }

    } else {

      if (bufferSerial.length() < 64) {
        bufferSerial += c;
      }
    }
  }
}

// RECIBIR COMANDOS DESDE EL ESP32

void leerComandosESP32() {

  while (esp32.available()) {

    char c = esp32.read();

    if (c == '\n' || c == '\r') {

      if (bufferESP32.length() > 0) {

        procesarComando(bufferESP32, esp32);
        bufferESP32 = "";
      }

    } else {

      if (bufferESP32.length() < 64) {
        bufferESP32 += c;
      }
    }
  }
}

// PROCESAR COMANDOS

void procesarComando(String comando, Print &respuesta) {

  comando.trim();
  comando.toUpperCase();

  if (comando == "ABRIR") {

    modoManual = true;
    abrirVentana();

    respuesta.println("OK: ABIERTA");

  } else if (comando == "CERRAR") {

    modoManual = true;
    cerrarVentana();

    respuesta.println("OK: CERRADA");

  } else if (comando == "AUTO") {

    modoManual = false;

    respuesta.println("OK: MODO AUTOMATICO");

  } else if (comando == "ESTADO") {

    respuesta.print("Temperatura: ");
    respuesta.println(ultimaTemperatura);

    respuesta.print("Humedad: ");
    respuesta.println(ultimaHumedad);

    respuesta.print("Ventana: ");
    respuesta.println(ventanaAbierta ? "ABIERTA" : "CERRADA");

    respuesta.print("Modo: ");
    respuesta.println(modoManual ? "MANUAL" : "AUTO");

  } else if (comando == "AYUDA") {

    respuesta.println("ABRIR, CERRAR, AUTO, ESTADO, AYUDA");

  } else {

    respuesta.println("Comando no reconocido");
  }
}