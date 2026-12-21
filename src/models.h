// models: every shape in Nova Wake.
#pragma once
#include "r3d.h"

extern model_t M_LARK;          // the player's ship: a forward-swept dart
extern model_t M_DRONE;         // the Shard's foot soldier: a long crystal
extern model_t M_NEEDLE;        // a dart that shoots
extern model_t M_SPINNER;       // a four-pointed star that turns
extern model_t M_MINE;          // a spiked ball
extern model_t M_RING;          // a Warden's hexagonal ring
extern model_t M_CORE;          // the gem inside a ring, and pickups
extern model_t M_CUBE;          // a segment of a coil, a shield pickup
extern model_t M_CHIP;          // a piece of wreckage
extern model_t M_ROCK[3];       // asteroids, three shapes
extern model_t M_ICE[3];        // ice, the same shapes
extern model_t M_PLANET;        // stage 1's pale moon
extern model_t M_GIANT;         // stage 2's banded giant
extern model_t M_GIANT_RING;    // its rings
extern model_t M_GATE;          // stage 4's hive gates
extern model_t M_SPIRE;         // stage 4's crystal spires
extern model_t M_BOSS_CORE;     // the Breaker's and the Queen's hearts
extern model_t M_LANTERN;       // stage 2's boss
extern model_t M_PANEL;         // the Lantern's windows

void models_init(void);
