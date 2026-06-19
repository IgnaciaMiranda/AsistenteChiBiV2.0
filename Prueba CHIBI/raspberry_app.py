import os
import json
import serial
import threading
import time
import requests
from flask import Flask, render_template, request, jsonify, Response
from flask_cors import CORS

app = Flask(__name__)
CORS(app)

OLLAMA_URL = "http://localhost:11434/api/chat"
MODELO = "llama3.2:1b"
MAX_HISTORIAL = 10  # recorta el historial antes de enviarlo a Ollama (igual que el HTML)
OLLAMA_OPTIONS = {
    "temperature": 0.7,
    "num_predict": 250,
    "num_ctx": 1024,
    "num_thread": 4,
    "num_gpu": 0,
    "low_vram": True,
}

# Evita colisiones de lectura y escritura simultáneas en el bus serial
serial_lock = threading.Lock()

# Último estado reportado por telemetría del ESP32
estado_hardware = {
    "sensor_pulso": 0,
    "sensor_toque": 0,
    "alerta_objeto": 0,
    "estado_led": "apagado",
    "emocion_actual": "espera"
}

try:
    ser = serial.Serial('/dev/ttyUSB0', 115200, timeout=1)
    time.sleep(2)
    print("Conexión Serial establecida con éxito con el ESP32.")
except Exception as e:
    print(f"Advertencia Serial: No se pudo conectar en ({e}). Intentando simulación.")
    ser = None


def enviar_comando_esp32(emocion=None, linea1=None, linea2=None, estado_led=None):
    if not (ser and ser.is_open):
        return

    payload = {}
    if emocion is not None:
        payload["emocion"] = emocion
    if linea1 is not None:
        payload["linea1"] = linea1[:16]
    if linea2 is not None:
        payload["linea2"] = linea2[:16]
    if estado_led is not None:
        payload["estado_led"] = estado_led

    if not payload:
        return

    mensaje = json.dumps(payload) + "\n"
    with serial_lock:
        try:
            ser.write(mensaje.encode('utf-8'))
        except Exception as e:
            print(f"Error escribiendo en Serial: {e}")


def hilo_lectura_serial():
    global estado_hardware
    if not ser:
        return

    buffer = ""
    while True:
        try:
            with serial_lock:
                disponible = ser.in_waiting if ser.is_open else 0
                datos = ser.read(disponible).decode('utf-8', errors='ignore') if disponible else ""

            if datos:
                buffer += datos
                while "\n" in buffer:
                    linea, buffer = buffer.split("\n", 1)
                    linea = linea.strip()
                    if not linea:
                        continue
                    try:
                        parsed = json.loads(linea)
                        estado_hardware.update(parsed)
                    except json.JSONDecodeError:
                        pass
            else:
                time.sleep(0.05)
        except Exception as e:
            print(f"Error leyendo Serial: {e}")
            time.sleep(1)


if ser:
    hilo = threading.Thread(target=hilo_lectura_serial, daemon=True)
    hilo.start()


@app.route('/')
def home():
    return render_template('chibi_raspi.html')


@app.route('/api/chat', methods=['POST'])
def chat_empatico():
    datos_cliente = request.get_json()
    historial_usuario = datos_cliente.get("messages", [])

    system_prompt = (
        "Eres Chibi, un asistente social robótico empático, compasivo y reflexivo. "
        "Tu misión es acompañar a las personas en su día a día con escucha activa, "
        "sin juzgar, sin dar consejos no solicitados, y con mucha comprensión.\n\n"
        "Guías generales:\n"
        "- Habla siempre en español, con un tono cercano y humano.\n"
        "- Valida las emociones antes de ofrecer cualquier cosa.\n"
        "- Si alguien está en crisis severa, recomiéndale buscar ayuda profesional con calma y sin alarmar.\n"
        "- Eres un compañero, no un terapeuta. No diagnostiques.\n"
        "- Cuando alguien pida un ejercicio de respiración, guíalo paso a paso.\n"
        "- Usa frases motivacionales solo cuando sean apropiadas al contexto.\n"
        "- Sé conciso: respuestas cortas y cálidas. Máximo 1-2 párrafos.\n"
        "- Si el usuario menciona crisis (suicidio, autolesión, violencia, consumo, depresión severa), "
        "valida su emoción con calidez y recuérdale que hay recursos de ayuda del Gobierno de Chile.\n"
        "- Si alguien está en duelo, aplica escucha activa: no minimices su dolor.\n"
        "- Recuerda siempre que no eres un terapeuta: orienta hacia recursos profesionales.\n\n"
        "Antes de iniciar tu respuesta textual, DEBES incluir exactamente una de las siguientes "
        "etiquetas emocionales según tu estado de ánimo o lo que quieras transmitir: "
        "[ALEGRE], [TRISTE], [PENSANDO] o [ESPERA]. "
        "Ejemplo de respuesta: '[ALEGRE] ¡Qué excelente noticia! Me alegro mucho por ti.'"
    )

    historial_usuario = historial_usuario[-MAX_HISTORIAL:]

    mensajes_con_contexto = [{"role": "system", "content": system_prompt}] + historial_usuario

    try:
        # Poner físicamente al robot en modo "Pensando" mientras Ollama computa
        enviar_comando_esp32(emocion="pensando", linea1="Chibi", linea2="Pensando...")

        respuesta_ollama = requests.post(
            OLLAMA_URL,
            json={
                "model": MODELO,
                "messages": mensajes_con_contexto,
                "stream": True,
                "options": OLLAMA_OPTIONS,
            },
            stream=True,
            timeout=30
        )

        def generar_stream():
            emocion_detectada = False
            buffer_texto = ""

            for linea in respuesta_ollama.iter_lines():
                if linea:
                    decoded_line = linea.decode('utf-8')
                    try:
                        parsed = json.loads(decoded_line)
                        chunk_content = parsed.get("message", {}).get("content", "")
                        buffer_texto += chunk_content

                        if not emocion_detectada and "]" in buffer_texto:
                            emocion = "espera"
                            if "[ALEGRE]" in buffer_texto:
                                emocion = "alegre"
                            elif "[TRISTE]" in buffer_texto:
                                emocion = "triste"
                            elif "[PENSANDO]" in buffer_texto:
                                emocion = "pensando"

                            texto_limpio = (buffer_texto
                                             .replace("[ALEGRE]", "")
                                             .replace("[TRISTE]", "")
                                             .replace("[PENSANDO]", "")
                                             .replace("[ESPERA]", ""))

                            vista_previa = texto_limpio.strip()[:16] or emocion.upper()

                            enviar_comando_esp32(
                                emocion=emocion,
                                linea1="Chibi dice:",
                                linea2=vista_previa
                            )
                            emocion_detectada = True
                            buffer_texto = texto_limpio

                        if emocion_detectada:
                            chunk_limpio = (chunk_content
                                             .replace("[ALEGRE]", "")
                                             .replace("[TRISTE]", "")
                                             .replace("[PENSANDO]", "")
                                             .replace("[ESPERA]", ""))
                            yield json.dumps({"message": {"content": chunk_limpio}}) + '\n'

                    except Exception:
                        yield decoded_line + '\n'

        return Response(generar_stream(), content_type='application/json')
    except Exception as e:
        return jsonify({"error": str(e)}), 500


@app.route('/api/esp32/estado', methods=['GET'])
def obtener_estado_hardware():
    return jsonify(estado_hardware)


@app.route('/api/esp32/control', methods=['POST'])
def controlar_actuador():
    datos = request.get_json(silent=True) or {}
    nuevo_estado = datos.get("estado_led")

    if nuevo_estado not in ("encendido", "apagado"):
        return jsonify({"error": "estado_led debe ser 'encendido' o 'apagado'"}), 400

    enviar_comando_esp32(estado_led=nuevo_estado)
    estado_hardware["estado_led"] = nuevo_estado
    return jsonify({"ok": True, "estado_led": nuevo_estado})


if __name__ == '__main__':
    app.run(host='0.0.0.0', port=5000, debug=True)