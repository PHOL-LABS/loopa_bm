// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "engine.h"
namespace loopa {
bool loadWav(const char* path, Sample& result);
bool saveProject(const char* path, const Engine& engine);
bool loadProject(const char* path, Engine& engine);
}
