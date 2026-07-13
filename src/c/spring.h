#pragma once

#include <stdint.h>

// Advances a damped Q8 spring using stable fixed-point substeps. The caller
// controls redraw cadence and may cap a delayed frame before passing dt_ms.
void spring_advance_q8(int32_t *position_q8, int32_t *velocity_q8,
                       int32_t target_q8, uint32_t dt_ms,
                       int stiffness, int damping);
