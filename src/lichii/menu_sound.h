// SPDX-FileCopyrightText: Copyright 2026 TuttiFrutti Project
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

/// Short interface sounds, like a console's menu: a soft tick as the selection moves and a
/// two-note chime when a game starts. Synthesized once and played from memory.
namespace UiSound {

enum class Kind {
    Select,
    Launch,
};

void Play(Kind kind);

} // namespace UiSound
