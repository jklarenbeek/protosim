/* A small, discrete SLAM experiment. Coordinates are cells. Heading is
 * known. Learn walls, correct missed wheel steps and close the loop. */
#include "../circuits/lab.h"
#include "../circuits/screen.h"
enum { W = 12, H = 8, FREE = 1, WALL = 2, TRAIL = 3 };
typedef struct {
  int8_t x, y;
} point;
static point ahead(point p, uint8_t dir) {
  const int8_t dx[] = {1, 0, -1, 0}, dy[] = {0, 1, 0, -1};
  return (point){p.x + dx[dir], p.y + dy[dir]};
}
static bool inside(point p) { return p.x >= 0 && p.x < W && p.y >= 0 && p.y < H; }

// Virtual chassis. Only four ranges and the floor mark reach the estimator.
static point chassis = {1, 1};
static bool blocked(point p) {
  return p.x <= 0 || p.y <= 0 || p.x >= W - 1 || p.y >= H - 1 || (p.x == 5 && (p.y == 3 || p.y == 4)) ||
         (p.y == 4 && (p.x == 7 || p.x == 8));
}
static uint8_t sonar(uint8_t dir) {
  point p = chassis;
  uint8_t range = 0;
  do {
    p = ahead(p, dir);
    ++range;
  } while (!blocked(p));
  return range;
}
static bool tape(void) { return chassis.x == 1 && chassis.y == 1; }
static void advance(uint8_t dir, bool slip) {
  point p = ahead(chassis, dir);
  if (!slip && !blocked(p)) chassis = p;
}

static uint8_t grid[H][W], range[4];
// Count contradictions with all rays in the previous map. Unknown cells
// carry no evidence. A tie keeps the wheel prediction.
static uint8_t trace(point pose, bool write) {
  uint8_t cost = 0;
  if (!inside(pose) || grid[pose.y][pose.x] == WALL) return 255;
  if (write) grid[pose.y][pose.x] = TRAIL;
  for (uint8_t d = 0; d < 4; d++) {
    point p = pose;
    for (uint8_t i = 1; i <= range[d]; i++) {
      p = ahead(p, d);
      if (!inside(p)) return 255;
      uint8_t *cell = &grid[p.y][p.x];
      bool wall = i == range[d];
      if (*cell && ((*cell == WALL) != wall)) cost++;
      if (write && *cell != TRAIL) *cell = wall ? WALL : FREE;
    }
  }
  return cost;
}
static void display(point pose) {
  for (uint8_t y = 0; y < H; y++) {
    oled_page(y, 16);
    for (uint8_t x = 0; x < W; x++) {
      for (uint8_t i = 0; i < 8; i++) {
        uint8_t v = grid[y][x], bits = 0;
        if (pose.x == x && pose.y == y)
          bits = i == 0 || i == 7 ? 0x3c : 0x7e;
        else if (v == WALL)
          bits = i == 0 || i == 7 ? 255 : 0x81;
        else if (v == TRAIL && (i == 3 || i == 4))
          bits = 0x18;
        else if (v == FREE && i == 3)
          bits = 8;
        oled_byte(bits);
      }
    }
    oled_end();
  }
}
int main(void) {
  lab_init();
  oled_init();
  DDRB = 7;
  point pose = {1, 1};
  uint8_t heading = 0, fixes = 0;
  bool slip = measure(0) > 511;
  for (uint8_t step = 0; step < 40; step++) {
    for (uint8_t d = 0; d < 4; d++)
      range[d] = sonar(d);
    point predicted = pose;
    uint8_t cost = trace(predicted, false);
    for (uint8_t d = 0; d < 4 && cost; d++) {
      point candidate = ahead(predicted, d);
      uint8_t mismatch = trace(candidate, false);
      if (mismatch < cost) {
        pose = candidate;
        cost = mismatch;
      }
    }
    if (cost) {
      say("lost\r\n");
      idle();
    }
    if (predicted.x != pose.x || predicted.y != pose.y) {
      fixes++;
      say("scan correction\r\n");
    }
    trace(pose, true);
    display(pose);
    if (step > 2 && tape()) {
      PORTB = 4;
      say("loop steps ");
      number(step);
      say(" fixes ");
      number(fixes);
      say(" pose ");
      number(pose.x);
      out(',');
      line(pose.y);
      for (uint8_t y = 0; y < H; y++) {
        for (uint8_t x = 0; x < W; x++)
          out(" .#+"[grid[y][x]]);
        say("\r\n");
      }
      idle();
    }
    // Follow the left wall. The two outputs are wheel enables.
    for (uint8_t i = 0; i < 4; i++) {
      uint8_t d = (heading + 3 + i) & 3;
      if (range[d] > 1) {
        if (d != heading) {
          PORTB = i == 0 ? 2 : 1;
          _delay_ms(1);
        }
        heading = d;
        break;
      }
    }
    PORTB = 3;
    _delay_ms(2);
    PORTB = 0;
    advance(heading, slip && step == 4);
    pose = ahead(pose, heading);
  }
  say("no checkpoint\r\n");
  idle();
}
