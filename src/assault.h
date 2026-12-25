#ifndef CITADEL_ASSET_DATA
#include "assault_parts.h"
#endif
enum { WAVE, BELT, ASSAULT, STAGE_CLEAR, STAGE_LOST };
#define ASTEROIDS 7

#ifndef CITADEL_ASSET_DATA
typedef struct { Vec low,high; } HitBox;
static const u8 partCapacity[PART_COUNT]={6,6,4,4,8};
u8 armor[PART_COUNT];
volatile u8 stage,partsDestroyed,rocksDestroyed,rockImpacts,partHitMask;
static u8 hudStage[2];
u8 impactLife;
Vec impactPosition;


u8 rockMask;
static bool beltEntered;

#else
extern volatile u8 stage;
#endif
