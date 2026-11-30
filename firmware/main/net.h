#pragma once
#include <stdbool.h>
#include <stddef.h>
#include "esp_partition.h"

typedef struct {
    bool delivered;    // el servidor recibió y guardó el audio
    bool transcribed;  // además lo pudo transcribir
    int words;         // palabras que entendió
    bool revive;       // la web dejó marcado que debe revivir
    int http_status;
} feed_result_t;

// Conecta al Wi-Fi (y sincroniza la hora) en segundo plano.
void net_start(void);
bool net_connected(void);
// Envía a la API el audio guardado en la partición, como WAV.
feed_result_t net_send_audio(const esp_partition_t *part, size_t pcm_bytes);
typedef enum { REPORT_FAILED, REPORT_OK, REPORT_REVIVE } report_t;
// Informa a la web el estado de la mascota. Con `ask_revive`, además pregunta si
// la web dejó marcado que debe revivir (REPORT_REVIVE).
report_t net_report_state(bool ask_revive);
