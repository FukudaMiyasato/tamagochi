# tamagochi

Dos partes:

- **Web** (esta carpeta): dashboard que recibe audios por una API, los transcribe con Whisper (OpenAI), les asigna un sentimiento y una categoría, y muestra en el home los gráficos y los textos. El audio no se guarda.
- **Firmware** ([firmware/](firmware/)): un tamagochi para ESP32-C3 con pantalla redonda que se alimenta enviando audios a esa API.

# Web

## Uso

Requiere Node 22.5 o superior.

```bash
npm install
cp .env.example .env   # y pon tu OPENAI_API_KEY
npm start
```

Home: http://localhost:3000

## API

| Método | Ruta | Descripción |
| --- | --- | --- |
| `POST` | `/api/audios` | Recibe un audio, lo transcribe y lo clasifica. Responde con el registro. |
| `GET` | `/api/audios` | Lista todos los audios, del más nuevo al más viejo. |
| `GET` | `/api/audios/:id` | Un registro. |
| `GET` | `/api/pet` | Estado de la mascota: vida, si murió, si está marcada para revivir, y las reglas. |
| `POST` | `/api/pet/state` | El dispositivo informa su vida y si murió (pide la clave si hay `API_KEY`). |
| `POST` | `/api/pet/revive` | Marca que la mascota revive con el próximo mensaje del dispositivo (botón del home). |
| `POST` | `/api/audios/:id/analyze` | Clasifica un texto que quedó sin sentimiento. |
| `GET` | `/api/audios/:id/file` | El audio, solo en registros antiguos que lo conservan. |
| `POST` | `/api/audios/:id/transcribe` | Reintenta una transcripción (solo registros antiguos con audio). |

Enviar un audio (multipart, campo `audio`):

```bash
curl -X POST http://localhost:3000/api/audios -F "audio=@nota.m4a"
```

O el audio crudo en el body:

```bash
curl -X POST "http://localhost:3000/api/audios?filename=nota.m4a" -H "Content-Type: audio/mp4" --data-binary @nota.m4a
```

Respuesta:

```json
{
  "id": 1,
  "audio_url": null,
  "original_name": "nota.m4a",
  "mime": "audio/mp4",
  "size": 48213,
  "status": "done",
  "text": "Hola, esto es una prueba.",
  "sentiment": "neutro",
  "category": "otro",
  "words": 5,
  "error": null,
  "created_at": "2026-11-24T20:51:00.000Z"
}
```

`sentiment` es `positivo`, `negativo` o `neutro`. `category` es el tema de la incidencia del cine: `promociones`, `boleteria`, `dulceria`, `limpieza`, `proyeccion`, `instalaciones`, `atencion`, `seguridad`, `personal` u `otro` (la lista y sus descripciones están en `server.js`). Las asigna un modelo de OpenAI (`gpt-4o-mini`; se cambia con `OPENAI_CHAT_MODEL`).

`words` es la cantidad de palabras de la transcripción; el tamagochi la usa para saber cuánto comió.

Formatos: mp3, m4a, mp4, wav, webm, ogg, flac, aac. Máximo 25 MB en local y 4 MB en Vercel.

## Tamagochi virtual

En `/tamagochi` hay un modelo 3D del dispositivo que funciona igual que el físico: mantén presionado BOOT (o la barra espaciadora), habla y suelta; graba con el micrófono del navegador y envía el audio a la misma API. Tiene la misma pantalla, sonidos, luz y reglas de vida (incluido dormir, morir, revivir con su propio botón Revivir y volverse golden o emo), y PWR lo apaga y enciende. Su vida es propia (se guarda en el navegador), no la del dispositivo físico. Si la API pide clave, la página la solicita y la guarda solo en ese navegador.

## Almacenamiento

Solo se guardan los registros (texto, sentimiento, categoría y fecha); el audio se descarta después de transcribirlo.

- **En local**: base SQLite en `data/` (fuera de git).
- **En Vercel**: Postgres. En el proyecto, pestaña Storage, conecta una base **Postgres**, por ejemplo Neon (crea `DATABASE_URL`), y en Settings → Environment Variables agrega `OPENAI_API_KEY`. Después vuelve a desplegar.

## Clave para subir audios

Si defines la variable `API_KEY` (en `.env` o en Vercel), `POST /api/audios` solo acepta peticiones con esa clave:

```bash
curl -X POST http://localhost:3000/api/audios -H "Authorization: Bearer TU_CLAVE" -F "audio=@nota.m4a"
```

El tamagochi la envía si está definida como `API_KEY` en `firmware/main/secrets.h`. Sin la variable, cualquiera puede subir audios.

Leer el listado es público siempre, porque lo usa el home.

# Firmware (tamagochi)

Placa: Spotpear Toy AI Core C3 1.28 (ESP32-C3, pantalla GC9A01 de 240x240, códec ES8311 con micrófono, botón BOOT).

- El aro alrededor de la pantalla es la vida. Baja 5% por cada hora despierto.
- Para alimentarlo: mantén presionado el botón BOOT, habla y suelta. El audio se envía a la API.
- Cada mensaje entregado devuelve 5% de vida, sin pasar de 100%.
- De 7 pm a 7 am (hora de Perú) duerme y no pierde vida. Necesita Wi-Fi para saber la hora; sin hora, no duerme.
- Si la vida llega a cero, muere y queda muerto: los mensajes ya no lo alimentan.
- Al morir avisa a la web (`POST /api/pet/state`; hasta 3 intentos si la web no responde). Muerto no sigue llamando: solo habla con la web al encender y al enviar un audio.
- Para revivirlo: en el home aparece el botón **Revivir**, que lo deja marcado. La placa pregunta por esa marca en dos momentos: al encender y al enviar un audio. Si está marcado, revive con 50% de vida; sin Wi-Fi o sin la marca, sigue muerto. Desde entonces es zombi (`assets/mascota-zombi.webp`), y eso ya no cambia.
- Al cerrar el día (cuando se duerme): si termina 3 días seguidos con más de 90% de vida se vuelve **golden**; si termina 3 días seguidos con menos de 10%, **emo**. Solo cambia desde el aspecto normal: una vez golden o emo, lo único que puede pasarle es volverse zombi al revivir.
- La vida se guarda en la placa: si la apagas, al volver descuenta las horas despierto que estuvo apagada.
- El Wi-Fi se toma del que ya tenía guardado el firmware original. Si no hay, crea `firmware/main/secrets.h` con `#define WIFI_SSID "..."` y `#define WIFI_PASSWORD "..."`. Para una red de respaldo, agrega `WIFI_SSID_2` y `WIFI_PASSWORD_2` (y hasta una tercera con `_3`): si una red no aparece tras dos intentos, prueba la siguiente.

- **Mascota:** hay cuatro aspectos de 15 expresiones cada uno, en `assets/`: `mascota.webp` (normal), `mascota-zombi.webp`, `mascota-golden.webp` y `mascota-emo.webp`. Para cambiarlas, reemplaza esas imágenes (misma disposición de 5x3) y ejecuta `python tools/make_sprites.py`, que regenera los sprites de la placa y de la web.
- **Sonidos:** melodías cortas por el parlante al encender, comer, fallar, tener hambre, morir y revivir. Volumen en `SOUND_VOLUME` (0 lo silencia).
- **Luz:** el LED de la placa respira en verde, amarillo o rojo según la vida; rojo fijo al grabar, azul al enviar, rosa al comer y naranja si falla. Brillo en `LED_BRIGHTNESS`.

Pines, URL de la API, volumen, brillo y reglas de vida están en [firmware/main/config.h](firmware/main/config.h).

Compilar y cargar (ESP-IDF 5.4):

```bash
. ~/esp/esp-idf/export.sh
cd firmware
idf.py set-target esp32c3
idf.py -p /dev/cu.usbmodem2101 flash monitor
```

Volver al firmware original (desde el respaldo en `backup/`, que no se sube a git):

```bash
esptool --port /dev/cu.usbmodem2101 write-flash 0 backup/firmware-original-16MB.bin
```
