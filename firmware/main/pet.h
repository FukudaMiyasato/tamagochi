#pragma once
#include <stdbool.h>

void pet_init(void);
// Descuenta el tiempo que pasó. Llamar seguido.
void pet_tick(void);
// Vida restante en milésimas (0..1000).
int pet_life(void);
bool pet_is_dead(void);
// Ya revivió alguna vez (cambia de aspecto).
bool pet_is_zombie(void);
// Es de noche: duerme y no pierde vida.
bool pet_is_asleep(void);
// Suma vida (en milésimas), sin pasar del máximo. Muerto no come.
void pet_feed(int gain);
// Lo revive (la web lo autorizó). Vuelve con REVIVE_LIFE.
void pet_revive(void);
// La muerte queda pendiente de avisar a la web hasta que se confirme la entrega.
bool pet_death_unreported(void);
// Para pruebas: true lo deja a 3 segundos de morir; false, vivo, lleno y sin haber revivido.
void pet_debug(bool dying);
void pet_death_reported(void);
