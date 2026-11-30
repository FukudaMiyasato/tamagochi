#pragma once
#include <stdbool.h>

void pet_init(void);
// Descuenta el tiempo que pasó. Llamar seguido.
void pet_tick(void);
// Vida restante en milésimas (0..1000).
int pet_life(void);
bool pet_is_dead(void);
// Aspecto de la mascota, en el orden de los juegos de sprites.
typedef enum {
    FORM_NORMAL,
    FORM_ZOMBIE,  // revivió: es definitivo
    FORM_GOLDEN,  // terminó 3 días seguidos con más de 90% de vida
    FORM_EMO,     // terminó 3 días seguidos con menos de 10%
} pet_form_t;
pet_form_t pet_form(void);
// Es de noche: duerme y no pierde vida.
bool pet_is_asleep(void);
// Suma vida (en milésimas), sin pasar del máximo. Muerto no come.
void pet_feed(int gain);
// Lo revive (la web lo autorizó). Vuelve con REVIVE_LIFE.
void pet_revive(void);
// La muerte queda pendiente de avisar a la web hasta que se confirme la entrega.
bool pet_death_unreported(void);
// Para pruebas por la consola serie: 'k' lo deja a 3 segundos de morir; 'n', vivo, lleno y
// con aspecto normal; 'e' evalúa el fin del día ahora; '0'..'9' fijan la vida en 5%, 15%... 95%.
void pet_debug(char cmd);
void pet_death_reported(void);
