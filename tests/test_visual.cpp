// Host-only geometry tests; no display mocks or hardware claims.
#define RADAR_RENDER_GEOMETRY_ONLY
#include "radar_renderer.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <string>

int main() {
  using namespace radar_visual;
  Pixel n = scopePoint(0, 30, 30);
  assert(n.x == CX && n.y == CY - RADIUS);
  Pixel e = scopePoint(75, 0, 75);
  assert(e.x == CX + RADIUS && e.y == CY);
  assert(inside(n));
  assert(!inside({CX+RADIUS+1,CY}));
  assert(!inside({CX+RADIUS,CY+1}));
  assert(inside(scopePoint(-50,0,150)));
  assert(std::fabs(sweepAngle(0)) < 0.001f);
  assert(std::fabs(sweepAngle(SWEEP_PERIOD_MS / 4) - RADAR_PI / 2) < 0.001f);
  assert(std::fabs(sweepAngle(SWEEP_PERIOD_MS)) < 0.001f);
  Pixel arrow[4];
  arrowOutline({CX,CY}, 0, arrow);
  assert(arrow[0].x == CX && arrow[0].y == CY-7);
  arrowOutline({CX,CY}, 90, arrow);
  assert(arrow[0].x == CX+7 && arrow[0].y == CY);
  arrowOutline({CX,CY}, 180, arrow);
  assert(arrow[0].x == CX && arrow[0].y == CY+7);
  assert(positionVisible(100, 130));
  assert(!positionVisible(100, 130.01));
  assert(!positionVisible(0, 100));
  assert(trailLevel(100,100) > trailLevel(100,190));
  assert(trailLevel(100,219) > 0);       // two-minute window, still lit at 119 s
  assert(trailLevel(100,220) == 0);
  assert(trailLevel(101,100) == 0);
  // Visible but never as bright as a label (5) or a target outline (7).
  assert(trailLevel(100,219) >= 2 && trailLevel(100,100) <= 4);
  assert(overlaps({1,1,8,8}, {7,7,5,5}));
  assert(!overlaps({1,1,8,8}, {9,1,5,5}));
  assert(boxInside({CX-20,CY-20,40,8}));
  assert(!boxInside({CX+85,CY-40,48,8}));
  // Layout: scope on screen, flush right, and clear of the left info panel.
  assert(CX + RADIUS < SCREEN_W && CY - RADIUS >= 0 && CY + RADIUS < SCREEN_H);
  assert(PANEL_W >= 90 && PANEL_W < CX - RADIUS);
  char label[9];
  cleanLabel("  DAL12 ", label);
  assert(std::string(label) == "DAL12");
  cleanLabel("        ", label);
  assert(label[0] == 0);
  std::puts("visual geometry: PASS");
}
