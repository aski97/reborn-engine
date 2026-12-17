/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * What a replayed session gave, against its reference (ADR 0055): replies and
 * saves field by field, captures pixel by pixel. Each difference is a line of
 * the report, so that a failed replay says what changed and where.
 *
 *   rb_replay_report report = {0};
 *   rb_replay_compare_replies("replies.jsonl", expected, actual, &report);
 *   if (report.differences > 0) {
 *       // replies.jsonl:412 "blink.state": result.score: expected 14, got 13
 *       fputs(report.text, stdout);
 *   }
 */
#ifndef RB_REPLAY_COMPARE_H
#define RB_REPLAY_COMPARE_H

#include <reborn/core/defines.h>

/*
 * How far a color channel may be from the reference, out of 255: too little to
 * see, and what a new version of the software driver may change in rounding.
 */
#define RB_REPLAY_COLOR_TOLERANCE 2

/* Differences spelled out, the others only counted: an early change alters all that follows. */
#define RB_REPLAY_REPORTED_MAX 20u

typedef struct rb_replay_report {
    u32 differences;
    /* One line per difference, '\0'-terminated; a line is shorter than 1 KB. */
    char  text[RB_REPLAY_REPORTED_MAX * 1024];
    usize length;
} rb_replay_report;

/*
 * Two files of replies (JSON lines), '\0'-terminated; cut into lines in place.
 * The size in bytes that screen.capture replies with is not compared: near
 * pixels compress differently, and the images are compared on their own.
 */
void rb_replay_compare_replies(const char *name, char *expected, char *actual,
                               rb_replay_report *report);

/* Two JSON documents, '\0'-terminated. */
void rb_replay_compare_json(const char *name, const char *expected, const char *actual,
                            rb_replay_report *report);

/* Two PNG files, as the engine writes them. */
void rb_replay_compare_images(const char *name, const u8 *expected, usize expected_size,
                              const u8 *actual, usize actual_size, rb_replay_report *report);

#endif /* RB_REPLAY_COMPARE_H */
