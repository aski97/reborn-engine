/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* The game's texts for the tests, from its own files: in English, unless a test changes it. */
#ifndef SEEDLING_TEXTS_FIXTURE_H
#define SEEDLING_TEXTS_FIXTURE_H

#include "seedling_texts.h"

/* Loaded once and kept until the process ends: under ctest each test has a process of its own. */
seedling_texts texts_fixture(rb_arena *frame);

#endif /* SEEDLING_TEXTS_FIXTURE_H */
