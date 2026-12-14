#include "bearite_api.h"
#include "bearite_il2cpp.h"
#include <stdlib.h>
#include <stdbool.h>
#include <time.h>

static const BeariteApi* g_api = NULL;
static const char* g_mod_id = NULL;

/* Состояния монстра (логика A-90 из DOORS) */
enum {
    STATE_IDLE = 0,
    STATE_WARNING = 1,
    STATE_ATTACK = 2
};

static int monster_state = STATE_IDLE;
static float state_timer = 15.0f;
static bool challenge_active = false;
static int coins_collected = 0;
static bool super_coin_active = false;

static float rand_range(float min, float max) {
    return min + (float)rand() / ((float)RAND_MAX / (max - min));
}

/* Запуск испытания на 50 монет */
static void start_coin_challenge(void) {
    challenge_active = true;
    coins_collected = 0;
    
    double chance = g_api->get_float(g_mod_id, "super_chance", 25.0);
    if ((rand() % 100) < (int)chance) {
        super_coin_active = true;
        g_api->log(g_mod_id, "[DOORS] Заспавнилась СУПЕР-МОНЕТА (даёт сразу 50 монет)!");
    } else {
        super_coin_active = false;
        g_api->log(g_mod_id, "[DOORS] Испытание началось! Собери 50 монет!");
    }

    /* СЮДА добавим вызов респавна всех монет на карте после чтения твоего лога Bearite */
}

/* Хук на Update игрока (проверка движения и таймер монстра) */
static void (*orig_player_update)(void* self, const void* method);
static void hook_player_update(void* self, const void* method) {
    orig_player_update(self, method);

    if (!g_api || !g_api->get_bool(g_mod_id, "enabled", true)) return;

    /* Примерный шаг кадра (~60 FPS). После проверки лога заменим на реальный Time.deltaTime и скорость игрока */
    float dt = 0.016f;
    bool is_moving = false; /* СЮДА привяжем реальную скорость медведя из лога */

    state_timer -= dt;

    if (monster_state == STATE_IDLE && state_timer <= 0.0f) {
        monster_state = STATE_WARNING;
        state_timer = 0.8f;
        g_api->log(g_mod_id, "[DOORS] СТОП! Монстр появляется — не двигайся!");
    }
    else if (monster_state == STATE_WARNING && state_timer <= 0.0f) {
        monster_state = STATE_ATTACK;
        state_timer = 1.2f;
    }
    else if (monster_state == STATE_ATTACK) {
        if (is_moving) {
            g_api->log(g_mod_id, "[DOORS] ТЫ ДВИНУЛСЯ! Все монеты на карте обновлены!");
            start_coin_challenge();
            monster_state = STATE_IDLE;
            state_timer = rand_range(20.0f, 45.0f);
        } else if (state_timer <= 0.0f) {
            monster_state = STATE_IDLE;
            state_timer = rand_range(15.0f, 35.0f);
            g_api->log(g_mod_id, "[DOORS] Монстр ушёл.");
        }
    }
}

/* Точка входа Bearite */
__attribute__((visibility("default")))
void bearite_mod_init(const BeariteApi* api, const char* mod_id) {
    g_api = api;
    g_mod_id = mod_id;
    srand((unsigned int)time(NULL));

    api->log(mod_id, "DOORS A-90 Mod загружен!");

    if (!bearite_il2cpp_init(api)) {
        api->log(mod_id, "Ошибка инициализации IL2CPP");
        return;
    }

    /* Хукаем обновление игрока (точное имя класса проверим по твоему логу) */
    bearite_hook_method(api, mod_id, "", "PlayerControllerBase", "Update", 0,
                        (void*)hook_player_update, (void**)&orig_player_update);
}
