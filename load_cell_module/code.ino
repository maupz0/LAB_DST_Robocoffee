#include <HX711.h>
#include <WiFi.h>
#include <WebServer.h>

// =====================================================
// CONFIGURACION WIFI Y SERVIDOR
// =====================================================

const char* WIFI_SSID     = "TU_RED_WIFI";
const char* WIFI_PASSWORD = "TU_PASSWORD";

// Servidor que recibe el producto y efectua la entrega
const char*    SERVIDOR_HOST   = "192.168.1.100";
constexpr uint16_t SERVIDOR_PUERTO = 8000;
const char*    SERVIDOR_RUTA   = "/producto";

// Este modulo tambien es servidor: el servidor externo le manda el estado
WebServer servidor(80);

// =====================================================
// ESTADOS DE LA ENTREGA (los define un tercero)
// =====================================================

enum EstadoEntrega : uint8_t {
  ESTADO_ERROR   = 1,  // Rojo
  ESTADO_STANDBY = 2,  // Verde
  ESTADO_OCUPADO = 3,  // Azul
  ESTADO_LLEGO   = 4,  // Amarillo
  ESTADO_REGRESA = 5   // Blanco
};

uint8_t estadoActual = ESTADO_STANDBY;
bool errorLocal = false;       // true si el HX711 falla
bool pendienteTara = false;    // la tara se ejecuta en loop(), no en el handler HTTP

// =====================================================
// LED RGB
// =====================================================

constexpr uint8_t PIN_LED_ROJO  = 25;
constexpr uint8_t PIN_LED_VERDE = 26;
constexpr uint8_t PIN_LED_AZUL  = 27;

// false: catodo comun | true: anodo comun
constexpr bool LED_ANODO_COMUN = false;

// =====================================================
// BASCULA HX711
// =====================================================

constexpr uint8_t PIN_HX711_DOUT = 18;
constexpr uint8_t PIN_HX711_SCK  = 19;

float factorCalibracion = -7050.0f;
constexpr uint8_t NUM_MUESTRAS = 10;

HX711 bascula;

unsigned long tiempoAnterior = 0;
constexpr unsigned long INTERVALO_LECTURA_MS = 500;

// Rangos de peso (gramos) de cada producto
// p1 = Espresso, p2 = Moka, p3 = Frappe
constexpr float P1_MIN = 5.0f;
constexpr float P2_MIN = 13.0f;
constexpr float P3_MIN = 20.5f;
constexpr float P3_MAX = 27.0f;

// Lecturas consecutivas iguales necesarias para confirmar un producto
// (5 lecturas x 500 ms = 2.5 s de estabilidad)
constexpr uint8_t LECTURAS_ESTABLES = 5;

int productoCandidato = 0;
uint8_t lecturasEstables = 0;
bool productoEnviado = false;

unsigned long ultimoIntentoEnvio = 0;
constexpr unsigned long REINTENTO_ENVIO_MS = 3000;

unsigned long ultimoIntentoWiFi = 0;
constexpr unsigned long REINTENTO_WIFI_MS = 10000;

// =====================================================
// LED
// =====================================================

void establecerColorRGB(uint8_t rojo, uint8_t verde, uint8_t azul) {
  if (LED_ANODO_COMUN) {
    rojo  = 255 - rojo;
    verde = 255 - verde;
    azul  = 255 - azul;
  }
  analogWrite(PIN_LED_ROJO, rojo);
  analogWrite(PIN_LED_VERDE, verde);
  analogWrite(PIN_LED_AZUL, azul);
}

void aplicarColorEstado(uint8_t estado) {
  switch (estado) {
    case ESTADO_ERROR:   establecerColorRGB(255, 0, 0);     break;  // Rojo
    case ESTADO_STANDBY: establecerColorRGB(0, 255, 0);     break;  // Verde
    case ESTADO_OCUPADO: establecerColorRGB(0, 0, 255);     break;  // Azul
    case ESTADO_LLEGO:   establecerColorRGB(255, 180, 0);   break;  // Amarillo
    case ESTADO_REGRESA: establecerColorRGB(255, 255, 255); break;  // Blanco
    default:             establecerColorRGB(0, 0, 0);       break;
  }
}

const char* nombreEstado(uint8_t estado) {
  switch (estado) {
    case ESTADO_ERROR:   return "Error";
    case ESTADO_STANDBY: return "Standby";
    case ESTADO_OCUPADO: return "Ocupado / en entrega";
    case ESTADO_LLEGO:   return "Llego a su destino";
    case ESTADO_REGRESA: return "Regresa a base";
    default:             return "Desconocido";
  }
}

// =====================================================
// CAMBIO DE ESTADO (punto unico de entrada)
// =====================================================

bool establecerEstado(uint8_t nuevo) {
  if (nuevo < ESTADO_ERROR || nuevo > ESTADO_REGRESA) {
    return false;
  }

  if (nuevo != estadoActual) {
    Serial.print("Estado: ");
    Serial.print(nombreEstado(estadoActual));
    Serial.print(" -> ");
    Serial.println(nombreEstado(nuevo));

    // Al ENTRAR a Standby se hace tara y se reinicia el ciclo de deteccion.
    // Solo en la transicion, para no poner en cero un producto que siga
    // sobre la bascula si el servidor repite "2".
    if (nuevo == ESTADO_STANDBY) {
      pendienteTara = true;
      productoCandidato = 0;
      lecturasEstables = 0;
      productoEnviado = false;
    }
  }

  estadoActual = nuevo;
  aplicarColorEstado(estadoActual);
  return true;
}

// =====================================================
// BASCULA
// =====================================================

void realizarTara() {
  if (!bascula.wait_ready_timeout(1000)) {
    Serial.println("ERROR: HX711 no listo, no se pudo hacer tara.");
    return;
  }
  bascula.tare(20);
  Serial.print("Tara terminada. Offset: ");
  Serial.println(bascula.get_offset());
}

// Devuelve 0 si no hay producto, o 1, 2, 3
int identificarProducto(float peso) {
  if (peso >= P1_MIN && peso < P2_MIN)  return 1;
  if (peso >= P2_MIN && peso < P3_MIN)  return 2;
  if (peso >= P3_MIN && peso <= P3_MAX) return 3;
  return 0;
}

// =====================================================
// ENVIO DEL PRODUCTO AL SERVIDOR (solo WiFi.h)
// =====================================================

bool enviarProducto(int producto) {
  if (WiFi.status() != WL_CONNECTED) {
    return false;
  }

  WiFiClient cliente;

  if (!cliente.connect(SERVIDOR_HOST, SERVIDOR_PUERTO, 3000)) {
    Serial.println("No se pudo conectar al servidor.");
    return false;
  }

  // Unico dato transmitido: "p1", "p2" o "p3"
  String cuerpo = "p";
  cuerpo += producto;

  String peticion = "POST ";
  peticion += SERVIDOR_RUTA;
  peticion += " HTTP/1.1\r\nHost: ";
  peticion += SERVIDOR_HOST;
  peticion += "\r\nContent-Type: text/plain\r\nContent-Length: ";
  peticion += cuerpo.length();
  peticion += "\r\nConnection: close\r\n\r\n";
  peticion += cuerpo;

  cliente.print(peticion);

  unsigned long inicio = millis();
  while (!cliente.available() && cliente.connected() &&
         millis() - inicio < 3000) {
    delay(10);
  }

  String lineaEstado = cliente.readStringUntil('\n');
  cliente.stop();

  bool exito = lineaEstado.indexOf(" 200 ") > 0;

  Serial.print("Envio p");
  Serial.print(producto);
  Serial.println(exito ? " OK" : " FALLO");

  return exito;
}

// =====================================================
// CICLO DE LECTURA
// =====================================================

void cicloBascula() {
  // Si hubo falla del HX711, intenta recuperarse
  if (errorLocal) {
    if (bascula.wait_ready_timeout(1000)) {
      errorLocal = false;
      Serial.println("HX711 recuperado.");
      establecerEstado(ESTADO_STANDBY);
    }
    return;
  }

  // Solo se detecta producto en Standby
  if (estadoActual != ESTADO_STANDBY) {
    return;
  }

  if (!bascula.wait_ready_timeout(1000)) {
    Serial.println("ERROR: HX711 no encontrado o no esta listo.");
    errorLocal = true;
    establecerEstado(ESTADO_ERROR);
    return;
  }

  float peso = bascula.get_units(NUM_MUESTRAS);
  int producto = identificarProducto(peso);

  Serial.print("Peso: ");
  Serial.print(peso, 1);
  Serial.print(" g | ");
  if (producto == 0) Serial.println("Esperando producto...");
  else { Serial.print("Producto p"); Serial.println(producto); }

  // Ya se envio: esperar a que el servidor cambie el estado
  if (productoEnviado) {
    return;
  }

  // Confirmacion por estabilidad
  if (producto != 0 && producto == productoCandidato) {
    if (lecturasEstables < 255) lecturasEstables++;
  } else {
    productoCandidato = producto;
    lecturasEstables = (producto != 0) ? 1 : 0;
  }

  if (productoCandidato != 0 && lecturasEstables >= LECTURAS_ESTABLES) {
    if (millis() - ultimoIntentoEnvio >= REINTENTO_ENVIO_MS) {
      ultimoIntentoEnvio = millis();
      if (enviarProducto(productoCandidato)) {
        productoEnviado = true;  // no se vuelve a enviar hasta el siguiente Standby
      }
    }
  }
}

// =====================================================
// SERVIDOR HTTP DEL MODULO (recibe el estado)
// =====================================================

// El servidor manda: GET /estado?valor=N  (N = 1 a 5)
// El modulo responde unicamente con el codigo HTTP, sin ningun texto.
void manejarEstado() {
  if (!servidor.hasArg("valor")) {
    servidor.send(400);
    return;
  }

  int numero = servidor.arg("valor").toInt();  // no numerico -> 0 -> invalido

  if (numero < 1 || numero > 5) {
    servidor.send(400);
    return;
  }

  establecerEstado((uint8_t)numero);
  servidor.send(200);
}

// =====================================================
// WIFI
// =====================================================

void conectarWiFi() {
  Serial.print("Conectando a ");
  Serial.println(WIFI_SSID);

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  unsigned long inicio = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - inicio < 20000) {
    delay(500);
    Serial.print(".");
  }
  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {
    Serial.print("WiFi conectado. IP: ");
    Serial.println(WiFi.localIP());
  } else {
    Serial.println("ERROR: no fue posible conectar al WiFi (se reintentara).");
  }
}

void vigilarWiFi() {
  if (WiFi.status() != WL_CONNECTED &&
      millis() - ultimoIntentoWiFi >= REINTENTO_WIFI_MS) {
    ultimoIntentoWiFi = millis();
    Serial.println("WiFi desconectado, reintentando...");
    WiFi.disconnect();
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  }
}

// =====================================================
// COMANDOS POR SERIAL (pruebas)
// =====================================================
//  t       -> Tara
//  c VALOR -> Cambiar factor de calibracion
//  f       -> Mostrar factor actual
//  e N     -> Simular estado N (1-5) como si lo mandara el servidor
//  h       -> Ayuda

void mostrarAyuda() {
  Serial.println("===== COMANDOS =====");
  Serial.println("t       -> Realizar tara");
  Serial.println("c VALOR -> Cambiar factor de calibracion");
  Serial.println("f       -> Mostrar factor actual");
  Serial.println("e N     -> Simular estado N (1-5)");
  Serial.println("h       -> Mostrar ayuda");
}

void procesarComandoSerie() {
  if (!Serial.available()) return;

  String comando = Serial.readStringUntil('\n');
  comando.trim();
  if (comando.length() == 0) return;

  if (comando.equalsIgnoreCase("t")) {
    realizarTara();
  }
  else if (comando.equalsIgnoreCase("f")) {
    Serial.print("Factor de calibracion actual: ");
    Serial.println(factorCalibracion, 6);
  }
  else if (comando.equalsIgnoreCase("h")) {
    mostrarAyuda();
  }
  else if (comando.startsWith("c ") || comando.startsWith("C ")) {
    float nuevoFactor = comando.substring(2).toFloat();
    if (nuevoFactor == 0.0f) {
      Serial.println("Factor no valido. No debe ser cero.");
      return;
    }
    factorCalibracion = nuevoFactor;
    bascula.set_scale(factorCalibracion);
    Serial.print("Nuevo factor de calibracion: ");
    Serial.println(factorCalibracion, 6);
  }
  else if (comando.startsWith("e ") || comando.startsWith("E ")) {
    int n = comando.substring(2).toInt();
    if (!establecerEstado((uint8_t)n)) {
      Serial.println("Estado no valido (1-5).");
    }
  }
  else {
    Serial.println("Comando no reconocido. Envia h para ver la ayuda.");
  }
}

// =====================================================
// SETUP / LOOP
// =====================================================

void setup() {
  Serial.begin(115200);
  Serial.setTimeout(100);
  delay(1000);

  pinMode(PIN_LED_ROJO, OUTPUT);
  pinMode(PIN_LED_VERDE, OUTPUT);
  pinMode(PIN_LED_AZUL, OUTPUT);

  // HX711
  bascula.begin(PIN_HX711_DOUT, PIN_HX711_SCK);

  if (!bascula.wait_ready_timeout(3000)) {
    Serial.println("ERROR: no se detecto el HX711.");
    errorLocal = true;
    establecerEstado(ESTADO_ERROR);
  } else {
    bascula.set_scale(factorCalibracion);
    realizarTara();
    establecerEstado(ESTADO_STANDBY);
  }

  // WiFi
  conectarWiFi();

  servidor.on("/estado", HTTP_GET, manejarEstado);
  servidor.onNotFound([]() {
    servidor.send(404);
  });
  servidor.begin();

  Serial.println("Servidor HTTP iniciado");
  mostrarAyuda();
}

void loop() {
  servidor.handleClient();
  procesarComandoSerie();
  vigilarWiFi();

  // La tara se hace aqui (no dentro del handler HTTP) para no bloquear la respuesta
  if (pendienteTara) {
    pendienteTara = false;
    realizarTara();
  }

  if (millis() - tiempoAnterior >= INTERVALO_LECTURA_MS) {
    tiempoAnterior = millis();
    cicloBascula();
  }
}
