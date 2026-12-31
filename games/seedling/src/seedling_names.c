/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* A name for each thing of the rules. */
#include "seedling_names.h"

rb_string seedling_facing_name(seedling_facing facing) {
    switch (facing) {
    case SEEDLING_FACING_DOWN:
        return RB_STRING("down");
    case SEEDLING_FACING_UP:
        return RB_STRING("up");
    case SEEDLING_FACING_LEFT:
        return RB_STRING("left");
    case SEEDLING_FACING_RIGHT:
        return RB_STRING("right");
    }
    return RB_STRING("unknown");
}

rb_string seedling_plant_name(seedling_plant plant) {
    switch (plant) {
    case SEEDLING_PLANT_NONE:
        return RB_STRING("none");
    case SEEDLING_PLANT_CARROT:
        return RB_STRING("carrot");
    case SEEDLING_PLANT_TULIP:
        return RB_STRING("tulip");
    case SEEDLING_PLANT_PUMPKIN:
        return RB_STRING("pumpkin");
    case SEEDLING_PLANT_COUNT:
        break;
    }
    return RB_STRING("unknown");
}

rb_string seedling_condition_name(seedling_condition condition) {
    switch (condition) {
    case SEEDLING_CONDITION_NONE:
        return RB_STRING("none");
    case SEEDLING_CONDITION_GROWING:
        return RB_STRING("growing");
    case SEEDLING_CONDITION_THIRSTY:
        return RB_STRING("thirsty");
    case SEEDLING_CONDITION_DYING:
        return RB_STRING("dying");
    case SEEDLING_CONDITION_DEAD:
        return RB_STRING("dead");
    case SEEDLING_CONDITION_RIPE:
        return RB_STRING("ripe");
    }
    return RB_STRING("unknown");
}

rb_string seedling_action_name(seedling_action_type type) {
    switch (type) {
    case SEEDLING_ACTION_HOE:
        return RB_STRING("hoe");
    case SEEDLING_ACTION_WATER:
        return RB_STRING("water");
    case SEEDLING_ACTION_FILL:
        return RB_STRING("fill");
    case SEEDLING_ACTION_GATHER:
        return RB_STRING("gather");
    case SEEDLING_ACTION_PULL:
        return RB_STRING("pull");
    case SEEDLING_ACTION_CHOP:
        return RB_STRING("chop");
    case SEEDLING_ACTION_BREAK:
        return RB_STRING("break");
    case SEEDLING_ACTION_MOW:
        return RB_STRING("mow");
    case SEEDLING_ACTION_BUY:
        return RB_STRING("buy");
    case SEEDLING_ACTION_TAKE:
        return RB_STRING("take");
    case SEEDLING_ACTION_BUILD:
        return RB_STRING("build");
    case SEEDLING_ACTION_PLANT:
        return RB_STRING("plant");
    }
    return RB_STRING("unknown");
}

rb_string seedling_obstacle_name(seedling_obstacle obstacle) {
    switch (obstacle) {
    case SEEDLING_OBSTACLE_NONE:
        return RB_STRING("none");
    case SEEDLING_OBSTACLE_WEEDS:
        return RB_STRING("weeds");
    case SEEDLING_OBSTACLE_TREE:
        return RB_STRING("tree");
    case SEEDLING_OBSTACLE_STONE:
        return RB_STRING("stone");
    case SEEDLING_OBSTACLE_TRUNK:
        return RB_STRING("trunk");
    case SEEDLING_OBSTACLE_BOULDER:
        return RB_STRING("boulder");
    case SEEDLING_OBSTACLE_BRAMBLES:
        return RB_STRING("brambles");
    case SEEDLING_OBSTACLE_COUNT:
        break;
    }
    return RB_STRING("unknown");
}

rb_string seedling_building_name(seedling_building building) {
    switch (building) {
    case SEEDLING_BUILDING_NONE:
        return RB_STRING("none");
    case SEEDLING_BUILDING_SPRINKLER:
        return RB_STRING("sprinkler");
    case SEEDLING_BUILDING_WELL:
        return RB_STRING("well");
    case SEEDLING_BUILDING_COUNT:
        break;
    }
    return RB_STRING("unknown");
}

rb_string seedling_tool_name(seedling_tool tool) {
    switch (tool) {
    case SEEDLING_TOOL_HANDS:
        return RB_STRING("hands");
    case SEEDLING_TOOL_CAN:
        return RB_STRING("can");
    case SEEDLING_TOOL_AXE:
        return RB_STRING("axe");
    case SEEDLING_TOOL_PICKAXE:
        return RB_STRING("pickaxe");
    case SEEDLING_TOOL_SCYTHE:
        return RB_STRING("scythe");
    case SEEDLING_TOOL_COUNT:
        break;
    }
    return RB_STRING("unknown");
}

rb_string seedling_refusal_name(seedling_refusal refusal) {
    switch (refusal) {
    case SEEDLING_REFUSAL_NONE:
        return RB_STRING("none");
    case SEEDLING_REFUSAL_TOOL:
        return RB_STRING("tool");
    case SEEDLING_REFUSAL_WATER:
        return RB_STRING("water");
    case SEEDLING_REFUSAL_SEEDS:
        return RB_STRING("seeds");
    case SEEDLING_REFUSAL_MONEY:
        return RB_STRING("money");
    case SEEDLING_REFUSAL_FAR_FROM_WATER:
        return RB_STRING("far_from_water");
    case SEEDLING_REFUSAL_FULL_CAN:
        return RB_STRING("full_can");
    case SEEDLING_REFUSAL_WATERED:
        return RB_STRING("watered");
    case SEEDLING_REFUSAL_LAND:
        return RB_STRING("land");
    case SEEDLING_REFUSAL_COUNT:
        break;
    }
    return RB_STRING("unknown");
}

rb_string seedling_customer_phase_name(seedling_customer_phase phase) {
    switch (phase) {
    case SEEDLING_CUSTOMER_PHASE_COMING:
        return RB_STRING("coming");
    case SEEDLING_CUSTOMER_PHASE_LOOKING:
        return RB_STRING("looking");
    case SEEDLING_CUSTOMER_PHASE_LEAVING:
        return RB_STRING("leaving");
    }
    return RB_STRING("unknown");
}

rb_string seedling_outcome_name(seedling_outcome outcome) {
    switch (outcome) {
    case SEEDLING_OUTCOME_NONE:
        return RB_STRING("none");
    case SEEDLING_OUTCOME_SERVED:
        return RB_STRING("served");
    case SEEDLING_OUTCOME_MISSED:
        return RB_STRING("missed");
    case SEEDLING_OUTCOME_CLOSED:
        return RB_STRING("closed");
    }
    return RB_STRING("unknown");
}
