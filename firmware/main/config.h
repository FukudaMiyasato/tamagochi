// Placa: Spotpear Toy AI Core C3 1.28 (ESP32-C3, GC9A01 240x240, códec ES8311).
#pragma once

// A dónde se envía cada audio.
#define API_URL "https://tamagochi-omega.vercel.app/api/audios?filename=comida.wav"
// A dónde informa su estado (vida, si murió) para que la web lo muestre.
#define PET_STATE_URL "https://tamagochi-omega.vercel.app/api/pet/state"

// Pantalla GC9A01 (SPI). No tiene pin de reset ni de retroiluminación.
#define PIN_LCD_SCLK 0
#define PIN_LCD_MOSI 21
#define PIN_LCD_CS   20
#define PIN_LCD_DC   1

// Códec de audio ES8311 (I2C para control, I2S para el micrófono).
#define PIN_I2C_SDA  3
#define PIN_I2C_SCL  4
#define PIN_I2S_MCLK 10
#define PIN_I2S_BCLK 8
#define PIN_I2S_WS   6
#define PIN_I2S_DIN  7

#define PIN_I2S_DOUT 5    // hacia el parlante
#define PIN_AMP      11   // enciende el amplificador del parlante
#define PIN_LED      2    // LED RGB (WS2812B) de la placa

// Botón BOOT: se mantiene presionado para grabar.
#define PIN_BUTTON   9

// Audio: 16 kHz, 16 bits, mono.
#define SAMPLE_RATE    16000
#define MIC_GAIN_DB    36.0f
#define REC_MAX_BYTES  (SAMPLE_RATE * 2 * 30)   // 30 segundos
#define REC_MIN_BYTES  (SAMPLE_RATE * 2 * 6 / 10) // menos de 0.6 s se descarta

// Para que el silencio no cuente como comida: una grabación solo se envía si
// tiene voz. Un bloque (32 ms) cuenta como voz si su volumen supera estas
// veces el del momento más callado de la misma grabación.
#define VOICE_RATIO_X10  25    // 2.5 veces
#define VOICE_MIN_MS     300   // voz mínima para enviar el audio

// Parlante y luz.
#define SOUND_VOLUME    60   // 0..100; 0 = sin sonido
#define LED_BRIGHTNESS  40   // 0..255; 0 = luz apagada

// Vida: baja 5% por cada hora despierto (20 horas despierto la vacían).
#define LIFE_MAX_MS        (20LL * 60 * 60 * 1000)
// Cada mensaje entregado devuelve 5% de vida (en milésimas). Nunca pasa de 100%.
#define GAIN_PER_MESSAGE   50
// Si muere, queda muerto hasta que lo revivan desde la web; vuelve con esta vida.
#define REVIVE_LIFE        500
// Duerme de 7 pm a 7 am (hora de Perú) y dormido no pierde vida.
#define SLEEP_HOUR         19
#define WAKE_HOUR          7
#define TIMEZONE           "<-05>5"
// Al cerrar el día (cuando se duerme): 3 días seguidos con más de 90% lo vuelven
// golden; 3 seguidos con menos de 10%, emo. Solo si sigue con el aspecto normal.
#define DAY_HIGH           900
#define DAY_LOW            100
#define DAYS_TO_CHANGE     3
// Cada cuánto informa su estado a la web aunque no pase nada.
#define REPORT_EVERY_MS    (15 * 60 * 1000)
