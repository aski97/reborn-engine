/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * What the rules' things are called by the commands, the log and the widgets, whatever the
 * language: "left", "carrot", "thirsty", "hoe"... What the player reads is seedling_texts.h's:
 * many of its keys end with these names.
 */
#ifndef SEEDLING_NAMES_H
#define SEEDLING_NAMES_H

#include <reborn/core/string.h>

#include "seedling_rules.h"

rb_string seedling_facing_name(seedling_facing facing);
rb_string seedling_plant_name(seedling_plant plant);
rb_string seedling_condition_name(seedling_condition condition);
rb_string seedling_action_name(seedling_action_type type);
rb_string seedling_obstacle_name(seedling_obstacle obstacle);
rb_string seedling_building_name(seedling_building building);
rb_string seedling_tool_name(seedling_tool tool);
rb_string seedling_refusal_name(seedling_refusal refusal);
rb_string seedling_customer_phase_name(seedling_customer_phase phase);
rb_string seedling_outcome_name(seedling_outcome outcome);

#endif /* SEEDLING_NAMES_H */
