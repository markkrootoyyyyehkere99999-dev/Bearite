#include "bearite_api.h"
#include "bearite_il2cpp.h"
#include "monster.h" /* Файл с массивом твоей картинки (внутри массив monster[]) */
#include "monster.h"
#include "supercoin.h" /* Файл с картинкой супер-монеты */

#include <stdlib.h>
#include <stdbool.h>
#include <string.h>
#include <stdio.h>
#include <time.h>

static const BeariteApi* g_api = NULL;
static const char* g_mod_id = NULL;

/* IL2CPP функции */
static void* (*il2cpp_object_new_fn)(void* klass) = NULL;
static void* (*il2cpp_array_new_fn)(void* elementTypeInfo, uintptr_t length) = NULL;
static void* (*il2cpp_object_unbox_fn)(void* obj) = NULL;

/* Текстура монстра */
static void* g_monster_tex = NULL;
static bool g_tex_tried = false;

/* Состояния монстра */
enum {
    STATE_IDLE = 0,
    STATE_WARNING = 1,
    STATE_ATTACK = 2
};

static int monster_state = STATE_IDLE;
static float state_timer = 15.0f;

/* Переменные испытания на 50 монет с таймером */
static bool challenge_active = false;
static float challenge_timer = 0.0f;    /* Сколько секунд осталось на сбор */
static int coins_collected = 0;
static bool super_coin_active = false;

typedef struct {
    float x, y, width, height;
} UnityRect;

static float rand_range(float min, float max) {
    return min + (float)rand() / ((float)RAND_MAX / (max - min));
}

/* Удаляет/скрывает заспавненные монеты после победы или проигрыша */
static void despawn_challenge_coins(void) {
    g_api->log(g_mod_id, "[DOORS] Испытание окончено — лишние монеты пропали с карты!");
    /* СЮДА впишем скрытие/удаление монет через GameObject.SetActive(false), когда посмотрим твой лог */
}

/* Запуск испытания на 50 монет с таймером */
static void start_coin_challenge(void) {
    challenge_active = true;
    coins_collected = 0;
    challenge_timer = 30.0f; /* 30 секунд на сбор 50 монет */

    double chance = g_api->get_float(g_mod_id, "super_chance", 25.0);
    if ((rand() % 100) < (int)chance) {
        super_coin_active = true;
        g_api->log(g_mod_id, "[DOORS] Заспавнилась СУПЕР-МОНЕТА (даёт сразу 50)! У тебя 30 секунд!");
    } else {
        super_coin_active = false;
        g_api->log(g_mod_id, "[DOORS] Собери 50 монет за 30 секунд!");
    }

    /* СЮДА добавим респавн всех монет на карте из твоего лога */
}

/* Загрузка твоей картинки monster[] в Unity */
static void init_monster_texture(void) {
    if (g_tex_tried) return;
    g_tex_tried = true;

    void* tex_cls = bearite_find_class("UnityEngine", "Texture2D");
    void* byte_cls = bearite_find_class("System", "Byte");
    void* img_conv_cls = bearite_find_class("UnityEngine", "ImageConversion");

    if (!tex_cls || !byte_cls || !img_conv_cls || !il2cpp_object_new_fn || !il2cpp_array_new_fn) return;

    void* tex = il2cpp_object_new_fn(tex_cls);
    void* tex_ctor = bearite_find_method("UnityEngine", "Texture2D", ".ctor", 2);
    int w = 2, h = 2;
    void* ctor_args[2] = { &w, &h };
    bearite_invoke(tex_ctor, tex, ctor_args);

    size_t len = sizeof(monster);
    void* byte_arr = il2cpp_array_new_fn(byte_cls, len);
    memcpy((char*)byte_arr + 32, monster, len);

    void* load_img = bearite_find_method("UnityEngine", "ImageConversion", "LoadImage", 2);
    if (load_img) {
        void* load_args[2] = { tex, byte_arr };
        bearite_invoke(load_img, NULL, load_args);
        g_monster_tex = tex;
    }
}

/* Отрисовка монстра на весь экран И таймера сбора монет (OnGUI) */
static void (*orig_ongui)(void* self, const void* method);
static void hook_ongui(void* self, const void* method) {
    orig_ongui(self, method);

    if (!g_api || !g_api->get_bool(g_mod_id, "enabled", true)) return;
    if (!g_tex_tried) init_monster_texture();

    /* 1. Рисуем монстра на весь экран при появлении/атаке */
    if ((monster_state == STATE_WARNING || monster_state == STATE_ATTACK) && g_monster_tex) {
        void* get_w = bearite_find_method("UnityEngine", "Screen", "get_width", 0);
        void* get_h = bearite_find_method("UnityEngine", "Screen", "get_height", 0);
        void* draw_tex = bearite_find_method("UnityEngine", "GUI", "DrawTexture", 2);

        if (get_w && get_h && draw_tex && il2cpp_object_unbox_fn) {
            void* w_obj = bearite_invoke(get_w, NULL, NULL);
            void* h_obj = bearite_invoke(get_h, NULL, NULL);
            if (w_obj && h_obj) {
                int sw = *(int*)il2cpp_object_unbox_fn(w_obj);
                int sh = *(int*)il2cpp_object_unbox_fn(h_obj);

                UnityRect full_screen = { 0.0f, 0.0f, (float)sw, (float)sh };
                void* draw_args[2] = { &full_screen, g_monster_tex };
                bearite_invoke(draw_tex, NULL, draw_args);
            }
        }
    }

    /* 2. Рисуем таймер и счётчик монет сверху экрана, если идёт испытание */
    if (challenge_active && bearite_il2.string_new) {
        void* gui_label = bearite_find_method("UnityEngine", "GUI", "Label", 2);
        if (gui_label) {
            char buf[128];
            snprintf(buf, sizeof(buf), "MONETY: %d / 50  |  VREMYA: %.1f s", coins_collected, challenge_timer);
            void* str_obj = bearite_il2.string_new(buf);
            UnityRect label_rect = { 40.0f, 40.0f, 500.0f, 60.0f };
            void* label_args[2] = { &label_rect, str_obj };
            bearite_invoke(gui_label, NULL, label_args);
        }
    }
}

/* Логика таймеров монстра и испытания на монеты */
static void (*orig_player_update)(void* self, const void* method);
static void hook_player_update(void* self, const void* method) {
    orig_player_update(self, method);

    if (!g_api || !g_api->get_bool(g_mod_id, "enabled", true)) return;

    float dt = 0.016f;
    bool is_moving = false; /* Привяжем к скорости медведя из твоего лога */

    /* Обратный отсчёт испытания на 50 монет */
    if (challenge_active) {
        challenge_timer -= dt;

        if (coins_collected >= 50) {
            /* Успел собрать 50 монет! */
            challenge_active = false;
            g_api->log(g_mod_id, "[DOORS] Успех! 50 монет собрано вовремя!");
            despawn_challenge_coins();
        }
        else if (challenge_timer <= 0.0f) {
            /* Время вышло — монеты пропадают, игрок проиграл испытание */
            challenge_active = false;
            g_api->log(g_mod_id, "[DOORS] Время вышло! Ты не успел собрать 50 монет!");
            despawn_challenge_coins();
            /* СЮДА можно добавить урон игроку (DamagePlayer) из твоего лога */
        }
    }

    /* Логика появления монстра (пока не идёт испытание) */
    if (!challenge_active) {
        state_timer -= dt;

        if (monster_state == STATE_IDLE && state_timer <= 0.0f) {
            monster_state = STATE_WARNING;
            state_timer = 0.8f;
            g_api->log(g_mod_id, "[DOORS] СТОП! Монстр появился!");
        }
        else if (monster_state == STATE_WARNING && state_timer <= 0.0f) {
            monster_state = STATE_ATTACK;
            state_timer = 1.2f;
        }
        else if (monster_state == STATE_ATTACK) {
            if (is_moving) {
                start_coin_challenge();
                monster_state = STATE_IDLE;
                state_timer = rand_range(20.0f, 45.0f);
            } else if (state_timer <= 0.0f) {
                monster_state = STATE_IDLE;
                state_timer = rand_range(15.0f, 35.0f);
            }
        }
    }
}

__attribute__((visibility("default")))
void bearite_mod_init(const BeariteApi* api, const char* mod_id) {
    g_api = api;
    g_mod_id = mod_id;
    srand((unsigned int)time(NULL));

    if (!bearite_il2cpp_init(api)) return;

    il2cpp_object_new_fn = (void* (*)(void*))api->il2cpp_symbol("il2cpp_object_new");
    il2cpp_array_new_fn = (void* (*)(void*, uintptr_t))api->il2cpp_symbol("il2cpp_array_new");
    il2cpp_object_unbox_fn = (void* (*)(void*))api->il2cpp_symbol("il2cpp_object_unbox");

    bearite_hook_method(api, mod_id, "", "PlayerControllerBase", "Update", 0,
                        (void*)hook_player_update, (void**)&orig_player_update);

    bearite_hook_method(api, mod_id, "", "PlayerControllerBase", "OnGUI", 0,
                        (void*)hook_ongui, (void**)&orig_ongui);
}
