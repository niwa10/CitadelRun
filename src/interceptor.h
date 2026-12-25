
#define INTERCEPTOR_PATTERNS 0x10000UL
#define FIGHTER_COUNT 3
#define FIGHTER_WRECK_TIME 22
#define FIGHTER_BREAKUP 16
#define ENEMY_SHOTS 2
#define SHOT_LIFE 24
#define VOLLEY_GAP 16
#define FIGHTER_EFFECTS 4
#define BOLT_SLOT (FIGHTER_COUNT*FIGHTER_EFFECTS)
#define IMPACT_SLOT (BOLT_SLOT+ENEMY_SHOTS)
#define PLAYER_ROUNDS 2
#define ROUND_SLOT (IMPACT_SLOT+1)
#define GUN_SLOT (ROUND_SLOT+PLAYER_ROUNDS)
#define DAMAGE_SLOT (GUN_SLOT+GUN_COUNT)
#define RADAR_SLOT (DAMAGE_SLOT+PART_COUNT)
#define EFFECT_SLOTS (RADAR_SLOT+FIGHTER_COUNT+2)
#define EFFECT_HIDE_Y 213
#define EFFECT_END_Y 216
#define SHIELD_MAX 3
#define FLIGHT_VIEW_BOTTOM 195

typedef struct { Vec pos,step; u8 life; } EnemyShot;
typedef struct { i8 x,y,z; } FighterVelocity;
typedef struct {
    Vec pos;
    u8 armor,heading,attackDelay,burstLife,breakaway;
    bool threatening;
} Fighter;
typedef struct { Vec view; bool visible,behind; } FighterView;
#ifndef CITADEL_ASSET_DATA
static EnemyShot enemyShots[ENEMY_SHOTS];
Fighter fighters[FIGHTER_COUNT];
static u8 volleyDelay;
static bool spritesEnabled;
bool effectsVisible;
u8 effectSat[(EFFECT_SLOTS+1)*4];
static u8 hudShield[2],hudThreat[2];
static const u16 effectSatLow[2]={0x0a00,0x0e00};
volatile u8 fighterKills,enemyFired,enemyHit,enemyDodged,playerShield;
volatile u8 fighterShotMask;
volatile u8 rearThreat;
volatile u8 fighterVisible,fighterDrawn,fighterLights,boltsDrawn;
#endif
