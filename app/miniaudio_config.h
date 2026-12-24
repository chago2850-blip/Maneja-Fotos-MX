// SPDX-License-Identifier: GPL-3.0-or-later
// De miniaudio solo se usan la salida de sonido y el micrófono; leer archivos le toca a FFmpeg.
#pragma once
#define MA_NO_DECODING
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#define MA_NO_ENGINE
#define MA_NO_NODE_GRAPH
#define MA_NO_RESOURCE_MANAGER
#include "terceros/miniaudio/miniaudio.h"
