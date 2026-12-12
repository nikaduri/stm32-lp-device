/**
 * @file    buttons.c
 * @brief   See buttons.h. STUB: power, input and persistence workstream.
 */
#include "buttons.h"
#include <string.h>

void        buttons_init(Buttons *b, bool held, uint32_t now_ms) { (void)held; (void)now_ms; memset(b, 0, sizeof(*b)); }
ButtonEvent buttons_update(Buttons *b, bool b1, bool b2, uint32_t now_ms) { (void)b; (void)b1; (void)b2; (void)now_ms; return BTN_NONE; }
bool        buttons_any_down(const Buttons *b) { (void)b; return false; }
