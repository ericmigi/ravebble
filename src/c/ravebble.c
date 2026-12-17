#include <pebble.h>

#define W PBL_DISPLAY_WIDTH
#define H PBL_DISPLAY_HEIGHT
#define CX (W / 2)
#define CY (H / 2)
#define QW (CX + 1)
#define QH (CY + 1)
#define ABS(v) ((v) < 0 ? -(v) : (v))

#define FRAME_MS 33
#define NUM_STARS 90
#define NUM_WAVES 6
#define NUM_RINGS 8
#define MAX_TAPS 5
#define OVERLAY_MS 1500
#define DROP_BEATS 8
#define AUTO_MODE_BEATS 32
#define AUTO_PALETTE_BEATS 16

#define PERSIST_MODE 1
#define PERSIST_PALETTE 2
#define PERSIST_BPM 3
#define PERSIST_AUTO 4

enum { MODE_PLASMA, MODE_TUNNEL, MODE_KALEIDO, MODE_MOIRE, MODE_LASERS, MODE_WARP, MODE_RINGS, MODE_COUNT };

static const char* const MODE_NAMES[MODE_COUNT] = {"PLASMA", "TUNNEL", "KALEIDO", "MOIRE", "LASERS", "WARP", "RINGS"};

typedef struct {
  uint8_t r, g, b;
} Rgb;

typedef struct {
  const char* name;
  uint8_t count;
  Rgb stops[6];
} Palette;

static const Palette PALETTES[] = {
    {"NEON", 4, {{255, 0, 255}, {0, 255, 255}, {0, 0, 170}, {255, 0, 85}}},
    {"ACID", 4, {{0, 0, 0}, {0, 255, 0}, {255, 255, 0}, {255, 0, 255}}},
    {"LASER", 4, {{0, 0, 0}, {0, 0, 255}, {0, 255, 255}, {255, 255, 255}}},
    {"FIRE", 4, {{0, 0, 0}, {255, 0, 0}, {255, 170, 0}, {255, 255, 85}}},
    {"ULTRAVIOLET", 4, {{0, 0, 85}, {170, 0, 255}, {255, 0, 170}, {0, 255, 255}}},
    {"RAINBOW", 6, {{255, 0, 0}, {255, 255, 0}, {0, 255, 0}, {0, 255, 255}, {0, 0, 255}, {255, 0, 255}}},
};
#define PALETTE_COUNT ((int)ARRAY_LENGTH(PALETTES))

static const uint8_t BAYER[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};

typedef struct {
  int16_t x, y, z;
} Star;

typedef struct {
  int16_t x, y, r;
  bool alive;
} Wave;

typedef struct {
  int16_t r;
  uint8_t color;
  bool alive;
} Ring;

static Window* s_window;
static Layer* s_canvas;
static AppTimer* s_timer;

static uint8_t s_sin[256];
static uint8_t s_qrad[QH][QW];
static uint8_t s_qang[QH][QW];
static uint8_t s_depth[256];
static uint8_t s_dither[16][256];
static uint8_t s_bright[256];
static uint8_t s_xterm[W];

static Star s_stars[NUM_STARS];
static Wave s_waves[NUM_WAVES];
static Ring s_rings[NUM_RINGS];

static int s_mode;
static int s_palette;
static bool s_auto = true;
static uint16_t s_bpm = 128;

static time_t s_start_s;
static uint32_t s_now;
static uint32_t s_beat_origin;
static uint32_t s_last_beat;
static uint32_t s_beats_total;
static uint8_t s_phase;
static uint8_t s_pulse;
static uint32_t s_t;
static uint32_t s_time_fixed;
static uint32_t s_last_tick;
static uint32_t s_frame_ms = FRAME_MS;
static uint32_t s_drop_until;
static uint32_t s_last_drag_wave;

static uint32_t s_taps[MAX_TAPS];
static int s_tap_count;

static uint32_t s_overlay_until;
static char s_overlay_text[24];

static uint32_t now_ms(void) {
  time_t seconds;
  uint16_t millis;
  time_ms(&seconds, &millis);
  return (uint32_t)(seconds - s_start_s) * 1000 + millis;
}

static bool is_drop(void) { return s_now < s_drop_until; }

static GColor bright_color(uint8_t index) { return (GColor){.argb = s_bright[index]}; }

static void show_overlay(const char* text) {
  strncpy(s_overlay_text, text, sizeof(s_overlay_text) - 1);
  s_overlay_text[sizeof(s_overlay_text) - 1] = '\0';
  s_overlay_until = s_now + OVERLAY_MS;
}

static uint32_t isqrt(uint32_t value) {
  uint32_t result = 0;
  uint32_t bit = 1u << 30;
  while (bit > value) {
    bit >>= 2;
  }
  while (bit) {
    if (value >= result + bit) {
      value -= result + bit;
      result = (result >> 1) + bit;
    } else {
      result >>= 1;
    }
    bit >>= 2;
  }
  return result;
}

static uint8_t quantize(int value, int threshold) {
  int level = (value * 3 + threshold) >> 8;
  return level > 3 ? 3 : level;
}

static uint8_t pack_color(int r, int g, int b, int threshold) {
  return 0xC0 | (quantize(r, threshold) << 4) | (quantize(g, threshold) << 2) | quantize(b, threshold);
}

static void build_palette(void) {
  const Palette* palette = &PALETTES[s_palette];
  for (int i = 0; i < 256; i++) {
    int position = i * palette->count;
    int segment = position >> 8;
    int fraction = position & 0xFF;
    Rgb from = palette->stops[segment];
    Rgb to = palette->stops[(segment + 1) % palette->count];
    int r = from.r + (to.r - from.r) * fraction / 256;
    int g = from.g + (to.g - from.g) * fraction / 256;
    int b = from.b + (to.b - from.b) * fraction / 256;
    for (int d = 0; d < 16; d++) {
      s_dither[d][i] = pack_color(r, g, b, BAYER[d] * 16 + 8);
    }
    int peak = r > g ? (r > b ? r : b) : (g > b ? g : b);
    if (peak < 40) {
      s_bright[i] = GColorWhiteARGB8;
    } else {
      s_bright[i] = pack_color(r * 255 / peak, g * 255 / peak, b * 255 / peak, 128);
    }
  }
}

static void build_tables(void) {
  for (int i = 0; i < 256; i++) {
    s_sin[i] = 128 + sin_lookup(i * TRIG_MAX_ANGLE / 256) * 127 / TRIG_MAX_RATIO;
    s_depth[i] = (uint8_t)(5600 / (i + 4));
  }
  for (int y = 0; y < QH; y++) {
    for (int x = 0; x < QW; x++) {
      uint32_t radius = isqrt(x * x + y * y);
      s_qrad[y][x] = radius > 255 ? 255 : radius;
      s_qang[y][x] = atan2_lookup(y, x) >> 8;
    }
  }
}

static void respawn_star(Star* star, bool anywhere) {
  star->x = (rand() % 2048) - 1024;
  star->y = (rand() % 2048) - 1024;
  star->z = anywhere ? 64 + rand() % 960 : 1024;
}

static void spawn_wave(int x, int y) {
  for (int i = 0; i < NUM_WAVES; i++) {
    if (!s_waves[i].alive) {
      s_waves[i] = (Wave){.x = x, .y = y, .r = 4, .alive = true};
      return;
    }
  }
}

static void spawn_ring(void) {
  for (int i = 0; i < NUM_RINGS; i++) {
    if (!s_rings[i].alive) {
      s_rings[i] = (Ring){.r = 0, .color = s_beats_total * 37, .alive = true};
      return;
    }
  }
}

static void set_mode(int mode) {
  s_mode = (mode + MODE_COUNT) % MODE_COUNT;
  show_overlay(MODE_NAMES[s_mode]);
}

static void set_palette(int palette) {
  s_palette = (palette + PALETTE_COUNT) % PALETTE_COUNT;
  build_palette();
}

static void on_beat(void) {
  s_beats_total++;
  spawn_ring();
  if (!s_auto) {
    return;
  }
  if (s_beats_total % AUTO_MODE_BEATS == 0) {
    set_mode(s_mode + 1);
  } else if (s_beats_total % AUTO_PALETTE_BEATS == 0) {
    set_palette(s_palette + 1);
  }
}

static void update_beat(void) {
  uint32_t elapsed = s_now - s_beat_origin;
  uint64_t position = (uint64_t)elapsed * s_bpm * 256 / 60000;
  uint32_t beat = (uint32_t)(position >> 8);
  s_phase = position & 0xFF;
  uint32_t remaining = 255 - s_phase;
  s_pulse = remaining * remaining >> 8;
  if (beat != s_last_beat) {
    s_last_beat = beat;
    on_beat();
  }
}

static int per_frame(int amount) { return amount * (int)s_frame_ms / FRAME_MS; }

static void update_stars(void) {
  int speed = per_frame(10 + s_pulse / 6 + (is_drop() ? 24 : 0));
  for (int i = 0; i < NUM_STARS; i++) {
    Star* star = &s_stars[i];
    star->z -= speed;
    if (star->z < 16) {
      respawn_star(star, false);
    }
  }
}

static void update_effects(void) {
  for (int i = 0; i < NUM_WAVES; i++) {
    if (s_waves[i].alive) {
      s_waves[i].r += per_frame(7);
      s_waves[i].alive = s_waves[i].r < 260;
    }
  }
  for (int i = 0; i < NUM_RINGS; i++) {
    if (s_rings[i].alive) {
      s_rings[i].r += per_frame(3 + s_pulse / 48);
      s_rings[i].alive = s_rings[i].r < 190;
    }
  }
  if (s_mode == MODE_WARP) {
    update_stars();
  }
}

static void tick(void* context) {
  s_now = now_ms();
  uint32_t elapsed = s_now - s_last_tick;
  s_frame_ms = elapsed > 100 ? 100 : elapsed;
  s_last_tick = s_now;
  update_beat();
  uint32_t speed = (23 * s_bpm / 128) * (256 + s_pulse) / 256;
  if (is_drop()) {
    speed *= 2;
  }
  s_time_fixed += s_frame_ms * speed;
  s_t = s_time_fixed >> 8;
  update_effects();
  layer_mark_dirty(s_canvas);
  s_timer = app_timer_register(FRAME_MS, tick, NULL);
}

typedef void (*RowRenderer)(uint8_t* row, int y, int x0, int x1);

static uint8_t s_shift;
static uint8_t s_t1, s_t2, s_t3, s_t4;
static int s_c1x, s_c1y, s_c2x, s_c2y;

static inline uint8_t full_angle(int dx, int dy, uint8_t quadrant_angle) {
  if (dx >= 0) {
    return dy >= 0 ? quadrant_angle : (uint8_t)(256 - quadrant_angle);
  }
  return dy >= 0 ? (uint8_t)(128 - quadrant_angle) : (uint8_t)(128 + quadrant_angle);
}

static void plasma_row(uint8_t* row, int y, int x0, int x1) {
  const uint8_t* dither = s_dither[(y & 3) * 4];
  const uint8_t* radius = s_qrad[ABS(y - CY)];
  int y_term = s_sin[(uint8_t)(y * 2 - s_t2)];
  for (int x = x0; x <= x1; x++) {
    int value = s_xterm[x] + y_term + s_sin[(uint8_t)(x + y + s_t3)] + s_sin[(uint8_t)(radius[ABS(x - CX)] * 4 - s_t4)];
    uint8_t index = (value >> 2) + s_shift;
    row[x] = dither[(x & 3) * 256 + index];
  }
}

static void tunnel_row(uint8_t* row, int y, int x0, int x1) {
  const uint8_t* dither = s_dither[(y & 3) * 4];
  int dy = y - CY;
  const uint8_t* radius = s_qrad[ABS(dy)];
  const uint8_t* angle = s_qang[ABS(dy)];
  int hole = 16 + (s_pulse >> 4);
  for (int x = x0; x <= x1; x++) {
    int dx = x - CX;
    int ax = ABS(dx);
    uint8_t r = radius[ax];
    if (r < hole) {
      row[x] = GColorBlackARGB8;
      continue;
    }
    uint8_t depth = s_depth[r];
    uint8_t u = depth + s_t1;
    uint8_t v = full_angle(dx, dy, angle[ax]) + (depth >> 1) + s_t2;
    uint8_t checker = ((u >> 5) ^ (v >> 5)) & 1;
    uint8_t index = u + (checker ? 128 : 0) + s_shift;
    row[x] = dither[(x & 3) * 256 + index];
  }
}

static void kaleido_row(uint8_t* row, int y, int x0, int x1) {
  const uint8_t* dither = s_dither[(y & 3) * 4];
  int dy = y - CY;
  const uint8_t* radius = s_qrad[ABS(dy)];
  const uint8_t* angle = s_qang[ABS(dy)];
  for (int x = x0; x <= x1; x++) {
    int dx = x - CX;
    int ax = ABS(dx);
    uint8_t a = full_angle(dx, dy, angle[ax]) + s_t4;
    uint8_t segment = a & 31;
    if (a & 32) {
      segment = 31 - segment;
    }
    uint8_t r = radius[ax];
    int value = s_sin[(uint8_t)(segment * 8 + s_t1)] + s_sin[(uint8_t)(r * 3 - s_t2)] +
                s_sin[(uint8_t)(segment * 5 + r * 2 + s_t3)];
    uint8_t index = ((value * 85) >> 8) + s_shift;
    row[x] = dither[(x & 3) * 256 + index];
  }
}

static void moire_row(uint8_t* row, int y, int x0, int x1) {
  const uint8_t* dither = s_dither[(y & 3) * 4];
  int dy1 = y - s_c1y;
  int dy2 = y - s_c2y;
  int dy1_squared = dy1 * dy1;
  int dy2_squared = dy2 * dy2;
  for (int x = x0; x <= x1; x++) {
    int dx1 = x - s_c1x;
    int dx2 = x - s_c2x;
    int d1 = (dx1 * dx1 + dy1_squared) >> 8;
    int d2 = (dx2 * dx2 + dy2_squared) >> 8;
    uint8_t index = (((d1 ^ d2) & 7) << 5) + (uint8_t)(d1 + s_shift);
    row[x] = dither[(x & 3) * 256 + index];
  }
}

static void render_pixels(GContext* ctx, RowRenderer renderer) {
  GBitmap* framebuffer = graphics_capture_frame_buffer(ctx);
  if (!framebuffer) {
    return;
  }
  int height = gbitmap_get_bounds(framebuffer).size.h;
  for (int y = 0; y < height; y++) {
    GBitmapDataRowInfo info = gbitmap_get_data_row_info(framebuffer, y);
    renderer(info.data, y, info.min_x, info.max_x);
  }
  graphics_release_frame_buffer(ctx, framebuffer);
}

static void prepare_pixel_frame(void) {
  uint32_t t = s_t;
  s_t1 = t;
  s_t2 = t * 3 / 2;
  s_t3 = t / 2;
  s_t4 = t * 5 / 4;
  s_shift = t >> 1;
  if (s_mode == MODE_PLASMA) {
    int frequency = 24 + (s_sin[(uint8_t)(t >> 3)] >> 3);
    for (int x = 0; x < W; x++) {
      s_xterm[x] = s_sin[(uint8_t)((x * frequency >> 3) + s_t1)];
    }
  } else if (s_mode == MODE_MOIRE) {
    int32_t a1 = t * 90;
    int32_t a2 = t * 130 + TRIG_MAX_ANGLE / 3;
    int swing = 50 + (s_pulse >> 3);
    s_c1x = CX + cos_lookup(a1) * swing / TRIG_MAX_RATIO;
    s_c1y = CY + sin_lookup(a1 * 2) * swing / TRIG_MAX_RATIO;
    s_c2x = CX + cos_lookup(-a2) * swing / TRIG_MAX_RATIO;
    s_c2y = CY + sin_lookup(a2) * swing / TRIG_MAX_RATIO;
  }
}

static GPoint polar(GPoint origin, int32_t angle, int length) {
  return GPoint(origin.x + cos_lookup(angle) * length / TRIG_MAX_RATIO,
                origin.y + sin_lookup(angle) * length / TRIG_MAX_RATIO);
}

static void fill_black(GContext* ctx) {
  graphics_context_set_fill_color(ctx, GColorBlack);
  graphics_fill_rect(ctx, GRect(0, 0, W, H), 0, GCornerNone);
}

static void draw_lasers(GContext* ctx) {
  fill_black(ctx);
  const GPoint origins[] = {GPoint(CX - 75, CY + 90), GPoint(CX + 75, CY + 90), GPoint(CX, CY - 115)};
  const int beams = 5;
  int32_t fan = TRIG_MAX_ANGLE / 28 + (s_pulse * TRIG_MAX_ANGLE / 6000);
  graphics_context_set_stroke_width(ctx, 1 + (s_pulse >> 6) + (is_drop() ? 2 : 0));
  for (int o = 0; o < 3; o++) {
    int32_t base = o == 2 ? TRIG_MAX_ANGLE / 4 : TRIG_MAX_ANGLE * 3 / 4;
    int32_t sweep = sin_lookup(s_t * 60 * (o + 1) + o * 9000) * (TRIG_MAX_ANGLE / 7) / TRIG_MAX_RATIO;
    for (int b = 0; b < beams; b++) {
      int32_t angle = base + sweep + (b - beams / 2) * fan;
      graphics_context_set_stroke_color(ctx, bright_color(o * 85 + b * 14 + s_t));
      graphics_draw_line(ctx, origins[o], polar(origins[o], angle, 380));
    }
    graphics_context_set_fill_color(ctx, GColorWhite);
    graphics_fill_circle(ctx, origins[o], 3 + (s_pulse >> 6));
  }
}

static GPoint project_star(const Star* star, int z, int32_t c, int32_t s) {
  int px = star->x * 150 / z;
  int py = star->y * 150 / z;
  return GPoint(CX + (px * c - py * s) / TRIG_MAX_RATIO, CY + (px * s + py * c) / TRIG_MAX_RATIO);
}

static void draw_warp(GContext* ctx) {
  fill_black(ctx);
  int32_t twist = sin_lookup(s_t * 20) * (TRIG_MAX_ANGLE / 16) / TRIG_MAX_RATIO;
  int32_t c = cos_lookup(twist);
  int32_t s = sin_lookup(twist);
  int tail = 60 + s_pulse / 2 + (is_drop() ? 160 : 0);
  for (int i = 0; i < NUM_STARS; i++) {
    Star* star = &s_stars[i];
    GPoint head = project_star(star, star->z, c, s);
    int dx = head.x - CX;
    int dy = head.y - CY;
    if (dx * dx + dy * dy > 140 * 140) {
      respawn_star(star, false);
      continue;
    }
    graphics_context_set_stroke_width(ctx, star->z < 250 ? 3 : star->z < 550 ? 2 : 1);
    graphics_context_set_stroke_color(ctx, bright_color(i * 7 + s_t));
    graphics_draw_line(ctx, project_star(star, star->z + tail, c, s), head);
  }
  graphics_context_set_fill_color(ctx, GColorWhite);
  graphics_fill_circle(ctx, GPoint(CX, CY), 2 + (s_pulse >> 5));
}

static void draw_polygon(GContext* ctx, int sides, int radius, int32_t rotation) {
  GPoint first = polar(GPoint(CX, CY), rotation, radius);
  GPoint previous = first;
  for (int i = 1; i <= sides; i++) {
    GPoint next = i == sides ? first : polar(GPoint(CX, CY), rotation + i * TRIG_MAX_ANGLE / sides, radius);
    graphics_draw_line(ctx, previous, next);
    previous = next;
  }
}

static void draw_rings(GContext* ctx) {
  fill_black(ctx);
  for (int i = 0; i < NUM_RINGS; i++) {
    Ring* ring = &s_rings[i];
    if (!ring->alive) {
      continue;
    }
    graphics_context_set_stroke_width(ctx, 2 + (190 - ring->r) / 24);
    graphics_context_set_stroke_color(ctx, bright_color(ring->color));
    graphics_draw_circle(ctx, GPoint(CX, CY), ring->r);
  }

  int radius = 55 + (s_pulse >> 3);
  graphics_context_set_stroke_width(ctx, 3);
  graphics_context_set_stroke_color(ctx, bright_color(s_t));
  draw_polygon(ctx, 3, radius, s_t * 150);
  graphics_context_set_stroke_color(ctx, bright_color(s_t + 128));
  draw_polygon(ctx, 3, radius, -(int32_t)s_t * 150 + TRIG_MAX_ANGLE / 2);
  graphics_context_set_stroke_width(ctx, 1);
  graphics_context_set_stroke_color(ctx, bright_color(s_t + 64));
  draw_polygon(ctx, 6, radius / 2 + 10, s_t * 300);

  const int dots = 24;
  int lead = (s_last_beat * 8 + s_phase / 32) % dots;
  for (int i = 0; i < dots; i++) {
    int distance = (lead - i + dots) % dots;
    if (distance > 4) {
      continue;
    }
    GPoint point = polar(GPoint(CX, CY), i * TRIG_MAX_ANGLE / dots - TRIG_MAX_ANGLE / 4, 116);
    graphics_context_set_fill_color(ctx, distance == 0 ? GColorWhite : bright_color(s_t + i * 10));
    graphics_fill_circle(ctx, point, 6 - distance);
  }
}

static void draw_waves(GContext* ctx) {
  for (int i = 0; i < NUM_WAVES; i++) {
    Wave* wave = &s_waves[i];
    if (!wave->alive) {
      continue;
    }
    graphics_context_set_stroke_width(ctx, wave->r < 120 ? 5 : 3);
    graphics_context_set_stroke_color(ctx, wave->r < 40 ? GColorWhite : bright_color(s_t + wave->r));
    graphics_draw_circle(ctx, GPoint(wave->x, wave->y), wave->r);
  }
}

static void draw_overlay(GContext* ctx) {
  if (s_now >= s_overlay_until) {
    return;
  }
  GRect box = GRect(CX - 85, CY - 22, 170, 44);
  graphics_context_set_fill_color(ctx, GColorBlack);
  graphics_fill_rect(ctx, box, 10, GCornersAll);
  graphics_context_set_stroke_color(ctx, bright_color(s_t));
  graphics_context_set_stroke_width(ctx, 2);
  graphics_draw_round_rect(ctx, box, 10);
  graphics_context_set_text_color(ctx, GColorWhite);
  graphics_draw_text(ctx, s_overlay_text, fonts_get_system_font(FONT_KEY_GOTHIC_28_BOLD),
                     GRect(box.origin.x, box.origin.y + 2, box.size.w, box.size.h), GTextOverflowModeTrailingEllipsis,
                     GTextAlignmentCenter, NULL);
}

static bool strobe_active(void) { return is_drop() && (s_phase < 24 || (s_phase >= 128 && s_phase < 152)); }

static void canvas_render(GContext* ctx) {
  if (strobe_active()) {
    graphics_context_set_fill_color(ctx, (s_last_beat & 1) ? GColorWhite : bright_color(s_t));
    graphics_fill_rect(ctx, GRect(0, 0, W, H), 0, GCornerNone);
    draw_overlay(ctx);
    return;
  }

  prepare_pixel_frame();
  switch (s_mode) {
    case MODE_PLASMA:
      render_pixels(ctx, plasma_row);
      break;
    case MODE_TUNNEL:
      render_pixels(ctx, tunnel_row);
      break;
    case MODE_KALEIDO:
      render_pixels(ctx, kaleido_row);
      break;
    case MODE_MOIRE:
      render_pixels(ctx, moire_row);
      break;
    case MODE_LASERS:
      draw_lasers(ctx);
      break;
    case MODE_WARP:
      draw_warp(ctx);
      break;
    case MODE_RINGS:
      draw_rings(ctx);
      break;
  }
  draw_waves(ctx);
  draw_overlay(ctx);
}

static void canvas_update(Layer* layer, GContext* ctx) { canvas_render(ctx); }

static void tap_tempo(void) {
  if (s_tap_count > 0 && s_now - s_taps[s_tap_count - 1] > 2000) {
    s_tap_count = 0;
  }
  if (s_tap_count == MAX_TAPS) {
    memmove(s_taps, s_taps + 1, sizeof(s_taps[0]) * (MAX_TAPS - 1));
    s_tap_count--;
  }
  s_taps[s_tap_count++] = s_now;
  if (s_tap_count >= 3) {
    uint32_t interval = (s_now - s_taps[0]) / (s_tap_count - 1);
    uint32_t bpm = (60000 + interval / 2) / interval;
    s_bpm = bpm < 60 ? 60 : bpm > 200 ? 200 : bpm;
    static char text[16];
    snprintf(text, sizeof(text), "%d BPM", s_bpm);
    show_overlay(text);
  }
  s_beat_origin = s_now;
  s_last_beat = 0;
  on_beat();
}

static void touch_handler(const TouchEvent* event, void* context) {
  s_now = now_ms();
  if (event->type == TouchEvent_Touchdown) {
    spawn_wave(event->x, event->y);
    tap_tempo();
  } else if (event->type == TouchEvent_PositionUpdate && s_now - s_last_drag_wave > 120) {
    spawn_wave(event->x, event->y);
    s_last_drag_wave = s_now;
  }
}

static void accel_tap_handler(AccelAxisType axis, int32_t direction) {
  s_now = now_ms();
  s_drop_until = s_now + DROP_BEATS * 60000 / s_bpm;
  show_overlay("DROP!");
  vibes_short_pulse();
}

static void up_click(ClickRecognizerRef recognizer, void* context) { set_mode(s_mode - 1); }

static void down_click(ClickRecognizerRef recognizer, void* context) { set_mode(s_mode + 1); }

static void select_click(ClickRecognizerRef recognizer, void* context) {
  set_palette(s_palette + 1);
  show_overlay(PALETTES[s_palette].name);
}

static void select_long_click(ClickRecognizerRef recognizer, void* context) {
  s_auto = !s_auto;
  show_overlay(s_auto ? "AUTO ON" : "AUTO OFF");
}

static void click_config_provider(void* context) {
  window_single_click_subscribe(BUTTON_ID_UP, up_click);
  window_single_click_subscribe(BUTTON_ID_DOWN, down_click);
  window_single_click_subscribe(BUTTON_ID_SELECT, select_click);
  window_long_click_subscribe(BUTTON_ID_SELECT, 500, select_long_click, NULL);
}

static void window_load(Window* window) {
  Layer* root = window_get_root_layer(window);
  s_canvas = layer_create(layer_get_bounds(root));
  layer_set_update_proc(s_canvas, canvas_update);
  layer_add_child(root, s_canvas);
}

static void window_unload(Window* window) { layer_destroy(s_canvas); }

static void load_settings(void) {
  if (persist_exists(PERSIST_MODE)) {
    s_mode = persist_read_int(PERSIST_MODE) % MODE_COUNT;
  }
  if (persist_exists(PERSIST_PALETTE)) {
    s_palette = persist_read_int(PERSIST_PALETTE) % PALETTE_COUNT;
  }
  if (persist_exists(PERSIST_BPM)) {
    s_bpm = persist_read_int(PERSIST_BPM);
  }
  if (persist_exists(PERSIST_AUTO)) {
    s_auto = persist_read_bool(PERSIST_AUTO);
  }
  if (s_bpm < 60 || s_bpm > 200) {
    s_bpm = 128;
  }
}

static void save_settings(void) {
  persist_write_int(PERSIST_MODE, s_mode);
  persist_write_int(PERSIST_PALETTE, s_palette);
  persist_write_int(PERSIST_BPM, s_bpm);
  persist_write_bool(PERSIST_AUTO, s_auto);
}

static void init(void) {
  time_ms(&s_start_s, NULL);
  srand(time(NULL));
  load_settings();
  build_tables();
  build_palette();
  for (int i = 0; i < NUM_STARS; i++) {
    respawn_star(&s_stars[i], true);
  }

  s_window = window_create();
  window_set_background_color(s_window, GColorBlack);
  window_set_click_config_provider(s_window, click_config_provider);
  window_set_window_handlers(s_window, (WindowHandlers){
                                           .load = window_load,
                                           .unload = window_unload,
                                       });
  window_stack_push(s_window, true);

  touch_service_subscribe(touch_handler, NULL);
  accel_tap_service_subscribe(accel_tap_handler);
  light_enable(true);

  s_now = now_ms();
  s_beat_origin = s_now;
  s_last_tick = s_now;
  show_overlay(MODE_NAMES[s_mode]);
  s_timer = app_timer_register(FRAME_MS, tick, NULL);
}

static void deinit(void) {
  app_timer_cancel(s_timer);
  touch_service_unsubscribe();
  accel_tap_service_unsubscribe();
  light_enable(false);
  save_settings();
  window_destroy(s_window);
}

int main(void) {
  init();
  app_event_loop();
  deinit();
}
