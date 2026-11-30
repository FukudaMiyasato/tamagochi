#include "pet.h"

#include <stdint.h>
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
static pet_form_t s_form;          // aspecto: normal, zombi, golden o emo
static uint8_t s_days_high;        // días seguidos que terminó con más de DAY_HIGH
static uint8_t s_days_low;         // días seguidos que terminó con menos de DAY_LOW
static int32_t s_eval_day;         // último día evaluado (0 = ninguno)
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
            awake += (to - t < 60 ? to - t : 60) * 1000;  // el último tramo puede ser menor a un minuto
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
    nvs_set_u8(h, "form", s_form);
    nvs_set_u8(h, "hi", s_days_high);
    nvs_set_u8(h, "lo", s_days_low);
    nvs_set_i32(h, "evday", s_eval_day);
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

// Cierre del día: con 3 días seguidos terminando arriba de DAY_HIGH se vuelve
// golden; con 3 seguidos debajo de DAY_LOW, emo. Solo cambia desde el aspecto
// normal: una vez golden, emo o zombi, estas reglas ya no aplican.
static void end_of_day(void)
{
    int life = pet_life();
    s_days_high = life > DAY_HIGH ? s_days_high + 1 : 0;
    s_days_low = (s_dead || life < DAY_LOW) ? s_days_low + 1 : 0;
    ESP_LOGI(TAG, "fin del día con vida %d: racha alta %d, racha baja %d", life, s_days_high, s_days_low);
    if (s_form == FORM_NORMAL && s_days_high >= DAYS_TO_CHANGE) {
        s_form = FORM_GOLDEN;
        ESP_LOGI(TAG, "se volvió golden");
    } else if (s_form == FORM_NORMAL && s_days_low >= DAYS_TO_CHANGE) {
        s_form = FORM_EMO;
        ESP_LOGI(TAG, "se volvió emo");
    }
}

// El día termina cuando se duerme. Toda la noche (hasta que despierta) cuenta
// como el cierre de ese día, por si la placa estaba apagada justo a esa hora.
static void check_end_of_day(void)
{
    time_t now = time(NULL);
    if (!asleep_at(now)) {
        return;
    }
    struct tm tm;
    time_t shifted = now - WAKE_HOUR * 3600;  // la madrugada pertenece al día anterior
    localtime_r(&shifted, &tm);
    int32_t day = (tm.tm_year + 1900) * 1000 + tm.tm_yday;
    if (day == s_eval_day) {
        return;
    }
    // Si se saltó algún día (placa apagada toda una noche), la racha se corta.
    struct tm prev_tm;
    time_t prev = shifted - 24 * 3600;
    localtime_r(&prev, &prev_tm);
    if (s_eval_day != (prev_tm.tm_year + 1900) * 1000 + prev_tm.tm_yday) {
        s_days_high = s_days_low = 0;
    }
    s_eval_day = day;
    end_of_day();
    save();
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
        if (nvs_get_u8(h, "form", &flag) == ESP_OK && flag <= FORM_EMO) {
            s_form = flag;
        } else if (nvs_get_u8(h, "zombie", &flag) == ESP_OK && flag) {
            s_form = FORM_ZOMBIE;  // guardado por la versión anterior
        }
        nvs_get_u8(h, "hi", &s_days_high);
        nvs_get_u8(h, "lo", &s_days_low);
        nvs_get_i32(h, "evday", &s_eval_day);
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
    ESP_LOGI(TAG, "vida %d/1000%s, forma %d, racha alta %d, racha baja %d", pet_life(), s_dead ? " (muerto)" : "", s_form,
             s_days_high, s_days_low);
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

    if (s_offline_applied) {
        check_end_of_day();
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
pet_form_t pet_form(void) { return s_form; }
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
    s_form = FORM_ZOMBIE;  // definitivo, aunque antes fuera golden o emo
    s_death_unreported = false;
    s_life_ms = (int64_t)REVIVE_LIFE * LIFE_MAX_MS / 1000;
    ESP_LOGI(TAG, "revive con vida %d/1000", pet_life());
    save();
}

void pet_debug(char cmd)
{
    if (cmd == 'e') {
        end_of_day();
    } else if (cmd >= '0' && cmd <= '9') {
        s_dead = false;
        s_life_ms = LIFE_MAX_MS * ((cmd - '0') * 10 + 5) / 100;
    } else if (cmd == 'k') {
        s_dead = false;
        s_life_ms = 3000;
    } else if (cmd == 'n') {
        s_dead = false;
        s_form = FORM_NORMAL;
        s_days_high = s_days_low = 0;
        s_life_ms = LIFE_MAX_MS;
    }
    s_death_unreported = false;
    save();
}
