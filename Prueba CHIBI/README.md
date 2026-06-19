# 🤖 CHIBI — Sistema Asistente Emocional Robótico Local

Arquitectura desacoplada de baja latencia que procesa un modelo de lenguaje de forma local en una Raspberry Pi y sincroniza el lenguaje corporal mediante comunicación serial interactiva hacia un microcontrolador ESP32.

## 🚀 Guía de Despliegue Paso a Paso

### 1. Requisitos Previos en Raspberry Pi
Asegúrate de actualizar los repositorios e instalar Ollama junto con las librerías necesarias de Python.

```bash
# Instalar Ollama en tu Raspberry Pi
curl -fsSL [https://ollama.com/install.sh](https://ollama.com/install.sh) | sh

# Descargar y verificar el modelo ligero optimizado para ejecución embebida
ollama run llama3.2:1b

# Instalar las dependencias de control del servidor web y comunicación
pip install flask flask-cors pyserial requests
```

### 2. Cableado de referencia (ESP32)
| Componente              | Pin ESP32 |
|--------------------------|-----------|
| LCD I2C (SDA / SCL)       | 21 / 22   |
| Sensor ultrasónico TRIG   | 5         |
| Sensor ultrasónico ECHO   | 18        |
| Sensor PIR                | 4         |
| Servo oreja izquierda     | 13        |
| Servo oreja derecha       | 12        |
| Actuador / LED            | 2         |
| Sensor táctil              | 27        |
| Sensor de pulso (analógico)| 34        |

### 3. Subir el firmware al ESP32
Abre `esp32_firmware/esp32_firmware/esp32_firmware.ino` en el IDE de Arduino, instala las librerías `LiquidCrystal_I2C`, `ESP32Servo` y `ArduinoJson` desde el gestor de librerías, selecciona tu placa ESP32 y súbelo.

### 4. Ejecutar el servidor en la Raspberry Pi
```bash
python3 raspberry_app.py
```
La Raspberry detecta automáticamente el ESP32 en `/dev/ttyUSB0` (cámbialo a `/dev/ttyACM0` en `raspberry_app.py` si tu placa usa USB nativo). Si no encuentra el puerto, corre en "modo simulado" sin bloquear la app web.

## 🔧 Correcciones aplicadas en esta versión
- Se agregó el endpoint `/api/esp32/control` en Flask, que el HTML ya llamaba pero no existía (causaba error 404 al usar el botón de actuador).
- El ESP32 ahora **reporta su estado real** (pulso, toque, distancia, LED) por Serial cada 500 ms, y la Raspberry lo lee en un hilo en segundo plano (`hilo_lectura_serial`) en vez de devolver siempre datos fijos en `/api/esp32/estado`.
- El LCD del ESP32 ahora **imprime el texto real** enviado por la Raspberry (`linea1` / `linea2`) en los estados alegre/triste/pensando, en vez de mensajes fijos que ignoraban lo recibido.
- Se agregó pin de actuador/LED (`PIN_LED = 2`) controlable desde la Raspberry vía el campo `estado_led` en el JSON serial.
- Se añadió un `Lock` para evitar colisiones de lectura/escritura en el puerto Serial entre el hilo de lectura y las escrituras del endpoint `/api/chat`.
- Se corrigió el nombre de la carpeta `sp32_firmware` → `esp32_firmware` para que coincida con el resto del proyecto.