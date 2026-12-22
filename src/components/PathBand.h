#pragma once

#include "UiAppHost.h"

class GfxRenderer;

// One line at the bottom of a file list with a rule above it. A path that is
// too long loses its beginning, so the end, which tells files apart, stays.
void pathBand(UiAppHost::UiScreen& screen, const GfxRenderer& renderer, const char* path);
