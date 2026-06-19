#include <WiFi.h>
#include <WebServer.h>
#include <ArduinoJson.h>
#include <ESP32Servo.h>

// ==========================================
// ─── CONFIGURACIÓN DE RED (Cambia esto) ───
// ==========================================
const char* ssid = "chibi";
const char* password = "Nachita12.";

WebServer server(80);

// ==========================================
// ─── ASIGNACIÓN DE PINES DEL HARDWARE ───
// ==========================================
const int PIN_LED_ESTADO  = 2;   // LED indicador/actuador (soporta PWM)
const int PIN_SERVO_EJE   = 13;  // Servo para gesticulación mecánica o movimientos de cables
const int PIN_TRIG_RADAR  = 12;  // Trigger del sensor de ultrasonido (Radar)
const int PIN_ECHO_RADAR  = 14;  // Echo del sensor de ultrasonido (Radar)
const int PIN_TOQUE       = 27;  // Sensor de toque / presencia digital
const int PIN_PULSO       = 34;  // Sensor de pulso cardíaco análogo (Pin ADC)

Servo miServo;

// ==========================================
// ─── VARIABLES DE ESTADO Y TELEMETRÍA ───
// ==========================================
String emocionActual = "espera"; 
String kaomojiActual = "ツ"; 
String estadoLed     = "apagado";

int lecturaPulso     = 72;
int lecturaToque     = 0;
int alertaObjeto     = 0;

// Control de tiempos asíncronos para animaciones (evita usar delay())
unsigned long previoMillisAnim     = 0;
unsigned long previoMillisSensado  = 0;
int pasoAnimacion                  = 0;
bool direccionServo                = true;

// ==========================================
// ─── PROTOTIPOS DE FUNCIONES ───
// ==========================================
void conectarWiFi();
void actualizarSensores();
void actualizarAnimaciones();
void manejarEstadoAPI();
void manejarControlAPI();
void manejarCORS();
void configurarCORS();

// ==========================================
// ─── CONFIGURACIÓN INICIAL (SETUP) ───
// ==========================================
void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.println("\n--- Iniciando Chibi OS Emocional ---");
  
  // Configuración de direcciones de pines
  pinMode(PIN_LED_ESTADO, OUTPUT);
  pinMode(PIN_TOQUE, INPUT);
  pinMode(PIN_TRIG_RADAR, OUTPUT);
  pinMode(PIN_ECHO_RADAR, INPUT);
  
  // Configuración segura del Servomotor para ESP32
  ESP32PWM::allocateTimer(0);
  miServo.setPeriodHertz(50);
  miServo.attach(PIN_SERVO_EJE, 500, 2400);
  miServo.write(90); // Posición neutra inicial (centro)

  // Conexión a la red local
  conectarWiFi();

  // Configuración de Endpoints de la API REST para el Frontend HTML
  server.on("/api/esp32/estado", HTTP_GET, manejarEstadoAPI);
  server.on("/api/esp32/control", HTTP_POST, manejarControlAPI);
  server.onNotFound(manejarCORS); 
  
  server.begin();
  Serial.println("Servidor API REST de Chibi activo.");
}

// ==========================================
// ─── BUCLE PRINCIPAL (LOOP) ───
// ==========================================
void loop() {
  server.handleClient();      // Procesa peticiones HTTP entrantes
  actualizarSensores();       // Escucha el entorno físico de forma no bloqueante
  actualizarAnimaciones();    // Ejecuta movimientos y luces según el estado actual
}

// ==========================================
// ─── ADQUISICIÓN DE DATOS DE SENSORES ───
// ==========================================
void actualizarSensores() {
  unsigned long actualMillis = millis();
  if (actualMillis - previoMillisSensado < 500) return; // Muestreo cada 500ms
  previoMillisSensado = actualMillis;

  // 1. Detección de Toque (Presencia)
  lecturaToque = digitalRead(PIN_TOQUE);

  // 2. Detección de Proximidad por Ultrasonido (Radar)
  digitalWrite(PIN_TRIG_RADAR, LOW);
  delayMicroseconds(2);
  digitalWrite(PIN_TRIG_RADAR, HIGH);
  delayMicroseconds(10);
  digitalWrite(PIN_TRIG_RADAR, LOW);
  
  long duracion = pulseIn(PIN_ECHO_RADAR, HIGH, 20000); // Timeout a los 20ms
  long distancia = duracion * 0.034 / 2;
  
  // Alerta si un objeto/persona está a menos de 30 cm
  if (distancia > 0 && distancia < 30) { 
    alertaObjeto = 1;
  } else {
    alertaObjeto = 0;
  }

  // 3. Sensor de Pulso Cardíaco (Lectura e interpretación básica)
  int analogoPulso = analogRead(PIN_PULSO);
  lecturaPulso = map(analogoPulso, 0, 4095, 60, 110); 
  if (lecturaPulso < 45 || lecturaPulso > 160) {
    lecturaPulso = 72; // Valor de contingencia estable
  }

  // Inyección de estados prioritarios por hardware (Interrupción lógica)
  if (alertaObjeto == 1 || lecturaToque == 1) {
    if (emocionActual == "espera") {
      emocionActual = "alerta";
      kaomojiActual = "\\(°Ω°)/";
    }
  } else if (emocionActual == "alerta") {
    emocionActual = "espera";
    kaomojiActual = "ツ";
  }
}

// ==========================================
// ─── GESTIÓN DE ANIMACIONES Y MOTORES ───
// ==========================================
void actualizarAnimaciones() {
  unsigned long actualMillis = millis();

  // --- CONTROL DEL ACTUADOR LED ---
  if (estadoLed == "encendido") {
    digitalWrite(PIN_LED_ESTADO, HIGH);
  } 
  else if (emocionActual == "espera" || emocionActual == "abrazo") {
    // Efecto "Respiración suave" de la luz (Onda Sinusoidal)
    int brillo = (sin(actualMillis / 600.0) * 127) + 128;
    analogWrite(PIN_LED_ESTADO, brillo);
  } 
  else if (emocionActual == "pensando") {
    // Luz titilante sutil de procesamiento
    int brillo = (sin(actualMillis / 100.0) * 50) + 150;
    analogWrite(PIN_LED_ESTADO, brillo);
  }
  else if (emocionActual == "triste" || emocionActual == "deprimido") {
    analogWrite(PIN_LED_ESTADO, 25); // Luz deprimida/baja constante
  }
  else if (emocionActual == "alerta" || emocionActual == "asustado" || emocionActual == "enojado") {
    // Estrobo o parpadeo rápido
    digitalWrite(PIN_LED_ESTADO, (actualMillis / 150) % 2); 
  }
  else {
    digitalWrite(PIN_LED_ESTADO, LOW);
  }

  // --- CONTROL GESTUAL CON EL SERVOMOTOR ---
  if (emocionActual == "pensando") {
    // Movimientos cortos oscilantes de duda/cómputo (Entre 80° y 100°)
    if (actualMillis - previoMillisAnim > 180) {
      previoMillisAnim = actualMillis;
      miServo.write(direccionServo ? 80 : 100);
      direccionServo = !direccionServo;
    }
  } 
  else if (emocionActual == "hablando") {
    // Gesticulación fluida e impredecible (Imita el habla)
    if (actualMillis - previoMillisAnim > 220) {
      previoMillisAnim = actualMillis;
      miServo.write(random(70, 111)); 
    }
  } 
  else if (emocionActual == "alerta" || emocionActual == "asustado") {
    // Reacción súbita física: se congela en un extremo (Tensión)
    miServo.write(135); 
  }
  else if (emocionActual == "enojado") {
    // Inclinación rígida hacia adelante/abajo
    miServo.write(50);
  }
  else if (emocionActual == "triste" || emocionActual == "deprimido") {
    // Caída lenta simulando desánimo u orejas caídas
    miServo.write(125);
  }
  else {
    // Retorno controlado al punto de reposo (90 grados) en estado de espera
    if (actualMillis - previoMillisAnim > 25) {
      previoMillisAnim = actualMillis;
      int posActual = miServo.read();
      if (posActual < 90) miServo.write(posActual + 1);
      if (posActual > 90) miServo.write(posActual - 1);
    }
  }
}

// ==========================================
// ─── ENDPOINTS DE LA API (MANEJO HTTP) ───
// ==========================================

// GET /api/esp32/estado
void manejarEstadoAPI() {
  configurarCORS();
  
  StaticJsonDocument<300> doc;
  doc["sensor_pulso"]   = lecturaPulso;
  doc["sensor_toque"]   = lecturaToque;
  doc["alerta_objeto"]  = alertaObjeto;
  doc["emocion_actual"] = emocionActual;
  doc["kaomoji"]        = kaomojiActual;
  doc["estado_led"]     = estadoLed;

  String respuesta;
  serializeJson(doc, respuesta);
  server.send(200, "application/json", respuesta);
}

// POST /api/esp32/control
void manejarControlAPI() {
  configurarCORS();
  if (!server.hasArg("plain")) {
    server.send(400, "text/plain", "Cuerpo HTTP vacío");
    return;
  }
  
  String cuerpo = server.arg("plain");
  StaticJsonDocument<300> doc;
  DeserializationError error = deserializeJson(doc, cuerpo);

  if (error) {
    server.send(400, "text/plain", "JSON corrupto o inválido");
    return;
  }

  // Mutación de estados mediante el payload JSON recibido
  if (doc.containsKey("estado_led")) {
    estadoLed = doc["estado_led"].as<String>();
  }
  if (doc.containsKey("emocion_actual")) {
    emocionActual = doc["emocion_actual"].as<String>();
  }
  if (doc.containsKey("kaomoji")) {
    kaomojiActual = doc["kaomoji"].as<String>();
  }

  // Traza de depuración en la consola de Arduino
  Serial.print("[Nueva Sincronización Web] Emoción: ");
  Serial.print(emocionActual);
  Serial.print(" | Expresión: ");
  Serial.println(kaomojiActual);

  server.send(200, "application/json", "{\"status\":\"sincronizado\"}");
}

// ==========================================
// ─── GESTIÓN DE CONEXIÓN Y PROTOCOLO CORS ──
// ==========================================
void conectarWiFi() {
  WiFi.begin(ssid, password);
  Serial.print("Conectando al punto de acceso");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\n¡Conexión establecida con éxito!");
  Serial.print("Dirección IP local de la ESP32: ");
  Serial.println(WiFi.localIP());
}

void configurarCORS() {
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.sendHeader("Access-Control-Allow-Methods", "POST,GET,OPTIONS");
  server.sendHeader("Access-Control-Allow-Headers", "Content-Type");
}

void manejarCORS() {
  if (server.method() == HTTP_OPTIONS) {
    configurarCORS();
    server.send(204);
  } else {
    server.send(404, "text/plain", "Endpoint no encontrado");
  }
}