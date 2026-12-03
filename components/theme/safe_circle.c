#include "safe_circle.h"
#include <math.h>

int32_t safe_circle_worst_corner_dist(int32_t dx, int32_t dy, int32_t w, int32_t h) {
    // The farthest corner from centre always extends further along each axis in the same
    // direction the box's own offset already leans (or either side, at dx/dy == 0).
    int32_t cx = dx + (dx >= 0 ? w / 2 : -(w / 2));
    int32_t cy = dy + (dy >= 0 ? h / 2 : -(h / 2));
    double dist = sqrt((double)cx * cx + (double)cy * cy);
    return (int32_t)(dist + 0.5);
}
