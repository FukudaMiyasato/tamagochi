#include "pet.h"

#include <stdlib.h>
#include <time.h>

#include "config.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "nvs.h"

static const char *TAG = "pet";

#define SAVE_EVERY_MS (5 * 60 * 1000)
#define VALID_EPOCH 1700000000  // si el reloj marca menos, todavía no se sincronizó
#define SAVE_VERSION 2          // 2: la vida guardada es sobre LIFE_MAX_MS de 20 horas

static int64_t s_life_ms = LIFE_MAX_MS;
static bool s_dead;
static bool s_zombie;              // ya revivió alguna vez: usa los otros sprites
static bool s_death_unreported;    // murió y la web todavía no lo sabe
static int64_t s_last_ms;
static int64_t s_last_save_ms;
static int64_t s_saved_epoch;      // hora del último guardado antes de este arranque
static bool s_offline_applied;     // ya se descontó el tiempo que estuvo apagado

static int64_t now_ms(void) { return esp_timer_get_time() / 1000; }

// Duerme entre SLEEP_HOUR y WAKE_HOUR (hora local). Sin hora real, se asume despierto.
static bool asleep_at(time_t t)
{
    if (t < VALID_EPOCH) {
        return false;
    }
    struct tm tm;
    localtime_r(&t, &tm);
    return tm.tm_hour >= SLEEP_HOUR || tm.tm_hour < WAKE_HOUR;
}

// Milisegundos despierto entre dos horas reales (dormido no pierde vida).
static int64_t awake_ms_between(time_t from, time_t to)
{
    if (to - from > 4 * 24 * 3600) {
        return LIFE_MAX_MS;  // más que suficiente para vaciar la vida
    }
    int64_t awake = 0;
    for (time_t t = from; t < to; t += 60) {
        if (!asleep_at(t)) {
            awake += 60 * 1000;
        }
    }
    return awake;
}

static void save(void)
{
    nvs_handle_t h;
    if (nvs_open("tama", NVS_READWRITE, &h) != ESP_OK) {
        return;
    }
    time_t now = time(NULL);
    nvs_set_u8(h, "ver", SAVE_VERSION);
    nvs_set_i32(h, "life_s", (int32_t)(s_life_ms / 1000));
    nvs_set_u8(h, "dead", s_dead);
    nvs_set_u8(h, "zombie", s_zombie);
    nvs_set_u8(h, "unrep", s_death_unreported);
    // Sin hora real no se sabrá cuánto estuvo apagado: mejor no descontar nada
    // que descontar de más con una hora vieja.
    nvs_set_i64(h, "epoch", (now > VALID_EPOCH && s_offline_applied) ? (int64_t)now : 0);
    nvs_commit(h);
    nvs_close(h);
    s_last_save_ms = now_ms();
}

static void die(void)
{
    s_life_ms = 0;
    s_dead = true;
    s_death_unreported = true;  // queda guardado: se avisa a la web cuando haya conexión
    ESP_LOGW(TAG, "murió de hambre");
}

void pet_init(void)
{
    setenv("TZ", TIMEZONE, 1);
    tzset();

    nvs_handle_t h;
    if (nvs_open("tama", NVS_READONLY, &h) == ESP_OK) {
        int32_t life_s;
        uint8_t ver = 1, flag = 0;
        nvs_get_u8(h, "ver", &ver);
        if (nvs_get_i32(h, "life_s", &life_s) == ESP_OK) {
            // La versión anterior guardaba la vida sobre una hora: se conserva el porcentaje.
            s_life_ms = ver < 2 ? (int64_t)life_s * 1000 * (LIFE_MAX_MS / 3600000) : (int64_t)life_s * 1000;
        }
        if (nvs_get_u8(h, "dead", &flag) == ESP_OK) {
            s_dead = flag;
        }
        if (nvs_get_u8(h, "zombie", &flag) == ESP_OK) {
            s_zombie = flag;
        }
        if (nvs_get_u8(h, "unrep", &flag) == ESP_OK) {
            s_death_unreported = flag;
        }
        nvs_get_i64(h, "epoch", &s_saved_epoch);
        nvs_close(h);
    }
    if (s_life_ms > LIFE_MAX_MS) {
        s_life_ms = LIFE_MAX_MS;
    }
    if (s_saved_epoch == 0) {
        s_offline_applied = true;  // primer arranque: no hay nada que descontar
    }
    s_last_ms = s_last_save_ms = now_ms();
    ESP_LOGI(TAG, "vida %d/1000%s%s", pet_life(), s_dead ? " (muerto)" : "", s_zombie ? " (revivido)" : "");
}

void pet_tick(void)
{
    int64_t t = now_ms();
    int64_t dt = t - s_last_ms;
    s_last_ms = t;

    // Al tener hora real, descuenta el tiempo que pasó apagado (solo las horas despierto).
    if (!s_offline_applied && time(NULL) > VALID_EPOCH) {
        time_t boot_epoch = time(NULL) - t / 1000;
        s_offline_applied = true;
        if (boot_epoch > s_saved_epoch && !s_dead) {
            int64_t lost = awake_ms_between((time_t)s_saved_epoch, boot_epoch);
            ESP_LOGI(TAG, "estuvo apagado %lld s (%lld s despierto)", (long long)(boot_epoch - s_saved_epoch),
                     (long long)(lost / 1000));
            s_life_ms -= lost;
            if (s_life_ms <= 0) {
                die();
            }
        }
        save();
    }

    if (!s_dead && !pet_is_asleep()) {
        s_life_ms -= dt;
        if (s_life_ms <= 0) {
            die();
            save();
        }
    }
    if (t - s_last_save_ms > SAVE_EVERY_MS) {
        save();
    }
}

int pet_life(void) { return (int)(s_life_ms * 1000 / LIFE_MAX_MS); }
bool pet_is_dead(void) { return s_dead; }
bool pet_is_zombie(void) { return s_zombie; }
bool pet_is_asleep(void) { return asleep_at(time(NULL)); }
bool pet_death_unreported(void) { return s_death_unreported; }

void pet_death_reported(void)
{
    if (s_death_unreported) {
        s_death_unreported = false;
        save();
    }
}

void pet_feed(int gain)
{
    if (gain <= 0 || s_dead) {
        return;  // muerto se queda muerto: solo revive desde la web
    }
    s_life_ms += (int64_t)gain * LIFE_MAX_MS / 1000;
    if (s_life_ms > LIFE_MAX_MS) {
        s_life_ms = LIFE_MAX_MS;
    }
    ESP_LOGI(TAG, "comió +%d, vida %d/1000", gain, pet_life());
    save();
}

void pet_revive(void)
{
    if (!s_dead) {
        return;
    }
    s_dead = false;
    s_zombie = true;
    s_death_unreported = false;
    s_life_ms = (int64_t)REVIVE_LIFE * LIFE_MAX_MS / 1000;
    ESP_LOGI(TAG, "revive con vida %d/1000", pet_life());
    save();
}

void pet_debug(bool dying)
{
    s_dead = false;
    s_death_unreported = false;
    if (dying) {
        s_life_ms = 3000;
    } else {
        s_zombie = false;
        s_life_ms = LIFE_MAX_MS;
    }
    save();
}
