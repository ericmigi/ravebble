// Host check of the beat tracker: cc -O2 -Isrc/c test/audio_test.c src/c/audio.c -lm && ./a.out
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "audio.h"

// burst: deliver frames in pairs with one timestamp, as after a slow render. jump_at: the clock
// leaps ahead an hour at this second.
static int s_mean_level;  // mean loudness after the first 3 s of the last run

static int s_pad = 1;      // the sustained 440 Hz pad, 0.1 of the amplitude; 3: a dense mix
static int s_restart_at;   // capture restarts (audio_reset) at this second, mid-song
static int s_back_at;      // the clock steps back 2 s at this second

static int run_full(double bpm, double amplitude, double seconds, int drop_percent, int burst, int jump_at,
                    int* onsets) {
  audio_init();
  int16_t frame[320];
  long n = 0;
  *onsets = 0;
  s_mean_level = 0;
  long level_sum = 0, level_frames = 0;
  double beat = 60.0 / bpm;
  for (int f = 0; f < seconds * 50; f++) {
    for (int i = 0; i < 320; i++, n++) {
      double t = n / 16000.0;
      double since = fmod(t, beat), off = fmod(t + beat / 2, beat);
      double kick = amplitude > 0 ? sin(2 * M_PI * 55 * since) * exp(-since * 25) : 0;
      double hat = amplitude > 0 && off < 0.03 ? ((rand() % 2001) - 1000) / 1000.0 * 0.3 : 0;
      double pad = amplitude > 0 ? 0.1 * s_pad * sin(2 * M_PI * 440 * t) : 0;
      double noise = ((rand() % 2001) - 1000) / 1000.0 * 0.01;
      double v = amplitude * (kick + hat + pad) + noise * 3000;
      frame[i] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
    }
    if (rand() % 100 >= drop_percent) {
      uint32_t now = burst ? (uint32_t)((f | 1) * 20 + 5) : (uint32_t)(f * 20 + 5 + rand() % 10);
      if (jump_at && f >= jump_at * 50) {
        now += 3600000;
      }
      if (s_back_at && f >= s_back_at * 50) {
        now -= 2000;
      }
      if (s_restart_at && f == s_restart_at * 50) {
        audio_reset();
      }
      if (!drop_percent && f % 7 == 3) {
        now -= 30;  // the emulator's clock steps back a little now and then
      }
      *onsets += audio_process(frame, 320, now);
      if (f >= 150) {
        level_sum += audio_level();
        level_frames++;
      }
    }
  }
  s_mean_level = level_frames ? (int)(level_sum / level_frames) : 0;
  return audio_bpm();
}

static int run(double bpm, double amplitude, double seconds, int drop_percent, int* onsets) {
  return run_full(bpm, amplitude, seconds, drop_percent, 0, 0, onsets);
}

int main(void) {
  int onsets;
  double tempos[] = {90, 110, 128, 140, 174};
  for (int i = 0; i < 5; i++) {
    int got = run(tempos[i], 12000, 10, 0, &onsets);
    printf("%.0f BPM -> %d BPM, %d onsets in 10 s, mean level %d\n", tempos[i], got, onsets, s_mean_level);
    assert(s_mean_level > 60);
    assert(fabs(got - tempos[i]) <= tempos[i] * 0.04);
    assert(onsets >= tempos[i] / 6 * 0.8);
    // A busy watch drops mic frames: timing must come from timestamps.
    got = run(tempos[i], 12000, 12, 60, &onsets);
    printf("  60%% frames dropped -> %d BPM\n", got);
    // Double or half time is the same beat to the visuals (offbeat hats make it ambiguous).
    assert(fabs(got - tempos[i]) <= tempos[i] * 0.04 || fabs(got - 2 * tempos[i]) <= tempos[i] * 0.08 ||
           fabs(2 * got - tempos[i]) <= tempos[i] * 0.04);
  }
  // Frames arriving two at a time still give every kick.
  int got = run_full(128, 12000, 10, 0, 1, 0, &onsets);
  printf("pairs of frames -> %d BPM, %d onsets\n", got, onsets);
  assert(abs(got - 128) <= 4 && onsets >= 128 / 6 * 0.8);
  // A clock jump starts the history over instead of stalling it.
  got = run_full(128, 12000, 16, 0, 0, 5, &onsets);
  printf("clock jump at 5 s -> %d BPM, %d onsets\n", got, onsets);
  assert(abs(got - 128) <= 4 && onsets >= 16 * 128 / 60 * 0.8);
  // Quiet music, 18 dB down, still registers.
  got = run_full(128, 1500, 10, 0, 0, 0, &onsets);
  printf("quiet music -> %d BPM, %d onsets, mean level %d\n", got, onsets, s_mean_level);
  assert(abs(got - 128) <= 5 && s_mean_level > 30);
  // Nonstop dense music for 5 minutes is never learned as noise.
  s_pad = 3;
  got = run(128, 12000, 300, 0, &onsets);
  printf("5 min nonstop mix -> %d BPM, mean level %d\n", got, s_mean_level);
  assert(abs(got - 128) <= 5 && s_mean_level > 200);
  // Capture restarting mid-song (a notification) still hears the song.
  s_restart_at = 20;
  got = run(128, 12000, 30, 0, &onsets);
  printf("restart mid-song -> %d BPM, mean level %d\n", got, s_mean_level);
  assert(abs(got - 128) <= 5 && s_mean_level > 200);
  s_restart_at = 0;
  s_pad = 1;
  // A 2 s step back of the clock starts the history over instead of freezing it.
  s_back_at = 5;
  got = run(128, 12000, 16, 0, &onsets);
  printf("clock 2 s back at 5 s -> %d BPM, %d onsets\n", got, onsets);
  assert(abs(got - 128) <= 5 && onsets >= 16 * 128 / 60 * 0.8);
  s_back_at = 0;
  run(128, 0, 10, 0, &onsets);
  printf("noise only -> %d BPM, %d onsets, mean level %d\n", audio_bpm(), onsets, s_mean_level);
  assert(onsets == 0 && s_mean_level == 0 && audio_bpm() == 0);
  puts("ok");
}
