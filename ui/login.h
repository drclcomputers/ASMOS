// Copyright (c) 2026 @drclcomputers. All rights reserved.
//
// This work is licensed under the terms of the MIT license.
// For a copy, see <https://opensource.org/licenses/MIT>.

#ifndef UI_LOGIN_H
#define UI_LOGIN_H

#include "lib/core.h"

void login_show(bool lock);
void login_fade_in(void);
bool login_animating(void);
bool login_active(void);
bool login_locked(void);
bool login_update(void);

const char *login_message(void);
void login_fill(const char *user, const char *password);
void login_submit(void);

#endif
