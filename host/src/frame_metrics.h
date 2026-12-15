#pragma once

#include <stdint.h>
#include <stdlib.h>

/* The host caps the loop at 60 Hz. Leave space for rounding, and flush early
 * if that cap changes. All timestamps use the same monotonic counter. */
enum { FRAME_LOG_SECONDS = 10, FRAME_GAP_LIMIT = 60 * FRAME_LOG_SECONDS + 4 };

/* Use a stable 60 Hz presentation clock. Absorb up to a quarter of a
 * refresh of jitter. A missed refresh or load starts a new schedule so we
 * never try to make up a long stall by firing a burst of frames. */
static inline uint64_t frame_delay(uint64_t *deadline, uint64_t start, uint64_t now, uint64_t frequency) {
    const uint64_t tolerance = frequency / 240;
    if (!*deadline || start > *deadline + tolerance) *deadline = start;
    *deadline += frequency / 60;
    if (*deadline > now) return *deadline - now;
    if (now - *deadline > tolerance) *deadline = now;
    return 0;
}

typedef struct {
    uint64_t last_swap, last_draw;
} FrameClock;

typedef struct {
    uint64_t elapsed, draw_gap, js, swap;
    int drawn;
} FrameSample;

/* Sample at swap completion. The first draw establishes the baseline, and
 * skips count toward the time until the next draw. Keep this clock across
 * report boundaries, but clear it while the loader menu owns the screen. */
static inline FrameSample frame_sample(FrameClock *clock, uint64_t start, uint64_t js_end,
                                       uint64_t swap_start, uint64_t end, int drawn) {
    FrameSample sample = {
        .elapsed = end - (clock->last_swap ? clock->last_swap : start),
        .draw_gap = drawn && clock->last_draw ? end - clock->last_draw : 0,
        .js = js_end - start, .swap = end - swap_start, .drawn = drawn
    };
    clock->last_swap = end;
    if (drawn) clock->last_draw = end;
    return sample;
}

typedef struct {
    uint64_t elapsed, js, swap;
    unsigned loops, drawn, count;
    uint64_t gaps[FRAME_GAP_LIMIT];
} FrameMetrics;

/* No allocation, sorting or floating point work on an ordinary tick.
 * The caller consumes the window when this returns true. */
static inline int frame_record(FrameMetrics *m, FrameSample s, uint64_t window_ticks) {
    m->elapsed += s.elapsed;
    m->js += s.js;
    m->swap += s.swap;
    ++m->loops;
    if (s.drawn) ++m->drawn;
    if (s.draw_gap && m->count < FRAME_GAP_LIMIT) m->gaps[m->count++] = s.draw_gap;
    return m->elapsed >= window_ticks || m->count == FRAME_GAP_LIMIT;
}

typedef struct {
    double seconds, fps, loop_hz, js_ms, swap_ms, p95_ms, worst_ms;
    unsigned loops, drawn, count, slow;
} FrameReport;

static int frame_gap_compare(const void *a, const void *b) {
    uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return (x > y) - (x < y);
}

static inline FrameReport frame_report(FrameMetrics *m, uint64_t frequency) {
    FrameReport r = { .loops = m->loops, .drawn = m->drawn, .count = m->count };
    const double ms = 1000.0 / frequency;
    r.seconds = (double)m->elapsed / frequency;
    if (m->elapsed) {
        r.fps = m->drawn / r.seconds;
        r.loop_hz = m->loops / r.seconds;
    }
    if (m->loops) {
        r.js_ms = m->js * ms / m->loops;
        r.swap_ms = m->swap * ms / m->loops;
    }
    if (m->count) {
        qsort(m->gaps, m->count, sizeof m->gaps[0], frame_gap_compare);
        r.p95_ms = m->gaps[(95 * m->count - 1) / 100] * ms;  /* nearest rank */
        r.worst_ms = m->gaps[m->count - 1] * ms;
        /* More than 1.5 refresh periods on a 60 Hz display, allowing for jitter. */
        while (r.slow < m->count && m->gaps[m->count - 1 - r.slow] > frequency / 40) ++r.slow;
    }
    m->elapsed = m->js = m->swap = 0;
    m->loops = m->drawn = m->count = 0;
    return r;
}
