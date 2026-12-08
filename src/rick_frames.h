#pragma once

#include <stdint.h>

/* ascii.live/rick: hugomd/ascii-live frames/rick.go, GPL-3.0.
   One source character is one pixel, 70x36, 27 frames. */

#define RICK_FRAME_COUNT 27
#define RICK_FRAME_W 70
#define RICK_FRAME_H 36

extern const uint8_t rick_frames[34020];
