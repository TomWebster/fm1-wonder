/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 the Christmas Carols project */
/* The app's half of the contract with the platform (after fm1-base's template/app.h, Copyright (C) 2026 Charles Vestal). */
#pragma once
#include <stdint.h>
#include "plat.h"
#define APP_NAME "CHRISTMAS CAROLS"
#define APP_SPLASH_RGB RGB(255, 196, 74)
#define APP_BLOCK 256u
#define APP_CANVAS_PX (240u * 54u)
enum { OBJ_SETTINGS, OBJ_PANEL, OBJ_NOBJ };
#define APP_STORE_MAP {0xFC000u, 0xDC000u}
void app_init(void);
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12);
void app_panic(void);
void app_ui_init(void);
void app_frame(void);
void app_input_only(void);
void app_say(const char *a, const char *b);
#ifdef PLAT_HOST
#define APP_HOST_EXPECT
int app_expect(const char *what, int *got);
#endif
