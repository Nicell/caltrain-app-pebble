#include "spring.h"

#define SPRING_INTEGRATION_STEP_MS 8

void spring_advance_q8(int32_t *position_q8, int32_t *velocity_q8,
                       int32_t target_q8, uint32_t dt_ms,
                       int stiffness, int damping) {
  if (!position_q8 || !velocity_q8 || stiffness < 0 || damping < 0) return;
  while (dt_ms) {
    uint32_t step = dt_ms > SPRING_INTEGRATION_STEP_MS ?
                    SPRING_INTEGRATION_STEP_MS : dt_ms;
    int32_t error = *position_q8 - target_q8;
    int64_t acceleration = -(int64_t)stiffness * error -
                           (int64_t)damping * *velocity_q8;
    *velocity_q8 += (int32_t)(acceleration * step / 1000);
    *position_q8 += (int32_t)((int64_t)*velocity_q8 * step / 1000);
    int32_t next_error = *position_q8 - target_q8;
    if ((error == 0 && next_error != 0) ||
        (error < 0 && next_error >= 0) ||
        (error > 0 && next_error <= 0)) {
      *position_q8 = target_q8;
      *velocity_q8 = 0;
      return;
    }
    dt_ms -= step;
  }
}
