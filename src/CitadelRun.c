#include "msxgl.h"
#include "vdp.h"
#include "bios.h"
#include "keyboard.h"
#include "memory.h"
#include "color.h"
#include "geo3d.h"


#define CX 128
#define CY 99
#define NEAR 20
#define COLS 32
#define ROWS 49
#define BOTTOM FLIGHT_VIEW_BOTTOM

typedef GeoVertex Vec;
typedef GeoPoint Point;
typedef GeoFace Face;

__sfr __at(0x9c) v9968Control;


#include "assault.h"
#include "battleship.h"
#include "interceptor.h"
#include "missions.h"
#include "player_mesh.h"
#include "world_models.h"
#include "flight_assets.h"
#include "hull_damage.h"
#include "fighter_wreck.h"

Vec ship;
u8 mission;
extern u8 missionComplete;
static Vec skyOrigin;
static u8 skyTravel,skySide,skyLift;
#define FIN_FLASH_FRAMES 4
#define FIN_DRIFT_FRAMES 22
#define FIN_EFFECT_FRAMES (FIN_FLASH_FRAMES+FIN_DRIFT_FRAMES)
static u8 finLife[2];
#define ENGINE_FIRE_FRAMES 12
static u8 engineFire[2];
#define BRIDGE_EFFECT_FRAMES 16
#define BRIDGE_DROP_FRAMES 7
static u8 bridgeLife;
#define BLAST_FRAMES 32
#define BLAST_BREAKUP 20
static u8 wreckBlast;
static bool wreckGlow;
static const Vec shipGun[]={{14,45,-120},{-112,20,26},{112,20,26}};
static u8 gunCharge,gunSide;
u8 gunArmor[GUN_COUNT];
static EnemyShot rounds[PLAYER_ROUNDS];
static bool roundFromAft[PLAYER_ROUNDS];
/* Velocity and fractional position are in sixteenths of a world unit. */
static Vec shipVelocity, shipFraction;
static Vec shipDrive, shipDrift;
static u8 cruiseSpeed,pursuit;
FighterVelocity fighterVelocity[FIGHTER_COUNT];
u8 leadFighter,leadFlight;
static i8 fighterBank[FIGHTER_COUNT],fighterPitch[FIGHTER_COUNT];
#define FIGHTER_RECOVERY_FRAMES 92
#define COUNTER_WARNING_FRAMES 24
static u8 fighterManeuver[FIGHTER_COUNT],fighterEvadeHeading[FIGHTER_COUNT];
static u8 fighterEvadeMode[FIGHTER_COUNT],fighterRecover[FIGHTER_COUNT];
u8 fighterCounterCharge[FIGHTER_COUNT];
volatile u8 fighterDodgeMask,fighterCounterShots;
static i16 faceDepth[FACE_COUNT];
Vec faceNormal[FACE_COUNT];
i32 facePlane[FACE_COUNT];
static u8 faceOrder[FACE_COUNT];
static u8 hudParts[2][PART_COUNT];
static i8 hudThrottle[2];
u8 yaw;
static u8 page, flash, cooldown, speedVideo;
static i8 pitch, throttle, yawRate, pitchRate;
static i8 playerBank,nosePitch;
static Vec gunStep;
static Point gunAim;
#define LOSS_DARK 6
#define LOSS_BURST 13
#define LOSS_END 35
static u8 lossAge,lossOrigin;
static i16 sy, cy, sp, cp;
volatile u8 frames, hits, kills, cpuMode;
volatile u8 geo3dActive, directFrames, nearClippedFaces, geoFault;
volatile u8 residentFrames;
Vec faceCenter[FACE_COUNT];
i16 viewMatrix[9];
Vec viewTranslation;

/* SDCC Z80 ABI: arguments HL/DE, 16-bit result DE. MULUW uses HL/BC. */
static i16 mul8(i16 v,i16 f) __naked
{
    v; f;
    __asm
        sra h
        rr l
        sra h
        rr l
        sra h
        rr l
        sra d
        rr e
        sra d
        rr e
        ld b,d
        ld c,e
        .db 0xed,0xc3
        sra h
        rr l
        sra h
        rr l
        sra h
        rr l
        ex de,hl
        ret
    __endasm;
}

i32 signedProduct(i16 a,i16 b) __naked
{
    a; b;
    __asm
        ; Multiply the two unsigned bit patterns and correct their high
        ; word for each negative operand. The low word is already exact.
        ld a,h
        push hl
        push de
        ld b,d
        ld c,e
        .db 0xed,0xc3
        ; SDCC returns the low word in DE and the high word in HL.
        ex de,hl
        pop bc
        bit 7,a
        jr z,product_check_second$
        or a
        sbc hl,bc
    product_check_second$:
        bit 7,b
        pop bc
        ret z
        or a
        sbc hl,bc
        ret
    __endasm;
}

static u16 projectionScale(u8 depth)
{
    /* Store the common normalized depths as bytes. The near-depth path
       rounds exactly like the original 16-bit table. */
    if(depth>=125) return farScale[depth-125];
    if(!depth) return 0;
    return (31744u+(depth>>1))/depth;
}

/* Signed coordinate times a positive Q8 projection multiplier. */
static i16 projectedOffset(i16 x,u16 scale) __naked
{
    x; scale;
    __asm
        ld b,d
        ld c,e
        bit 7,h
        jr nz,negative$
        .db 0xed,0xc3
        ld d,e
        ld e,h
        ret
negative$:
        xor a
        sub l
        ld l,a
        ld a,#0
        sbc a,h
        ld h,a
        .db 0xed,0xc3
        xor a
        sub h
        ld h,a
        ld a,#0
        sbc a,e
        ld d,a
        ld e,h
        ret
    __endasm;
}

u8 scorchMask[FACE_COUNT];
Vec scorches[SCORCH_COUNT][4];

static void reset(void)
{
    u8 i;
    if(geo3dActive) {
        u8 biosSlot=Sys_GetPageSlot(0);
        Sys_SetPage0Slot(g_ROMSlotID);
        rebuildHull();
        Sys_SetPage0Slot(biosSlot);
        EnableInterrupt();
    }
    ship.x=0; ship.y=0; ship.z=-1260;
    skyOrigin=ship;
    skyTravel=skySide=skyLift=0;
    cruiseSpeed=8;
    shipDrive=shipVelocity=(Vec){0,0,128};
    shipDrift=(Vec){0,0,0};
    shipFraction=(Vec){0,0,0};
    yaw=0; pitch=0; throttle=0; yawRate=0; pitchRate=0;
    playerBank=nosePitch=0;
    gunStep=(Vec){0,0,96};
    lossAge=lossOrigin=0;
    flash=0; cooldown=0; hits=0; kills=0;
    stage=WAVE;
    mission=1;
    partsDestroyed=rocksDestroyed=rockImpacts=partHitMask=impactLife=0;
    finLife[0]=finLife[1]=0;
    engineFire[0]=engineFire[1]=0;
    bridgeLife=0;
    wreckBlast=0;
    gunCharge=gunSide=0;
    Mem_Set(2,gunArmor,sizeof(gunArmor));
    rounds[0].life=rounds[1].life=0;
    pursuit=FIGHTER_COUNT;
    leadFighter=255;
    rockMask=(1<<ASTEROIDS)-1;
    beltEntered=false;
    for(i=0;i<PART_COUNT;++i) armor[i]=partCapacity[i];
    static const Fighter formation[]={
        {{42,22,-996},2,0,12,0,0,false},
        {{-120,55,-875},2,1,18,0,0,false},
        {{118,83,-738},2,7,24,0,0,false}
    };
    static const FighterVelocity entry[]={{0,0,-20},{14,0,-14},{-14,0,-14}};
    Mem_Copy(formation,fighters,sizeof(fighters));
    Mem_Copy(entry,fighterVelocity,sizeof(fighterVelocity));
    Mem_Set(0,fighterBank,sizeof(fighterBank));
    Mem_Set(0,fighterPitch,sizeof(fighterPitch));
    Mem_Set(0,fighterManeuver,sizeof(fighterManeuver));
    Mem_Set(0,fighterRecover,sizeof(fighterRecover));
    Mem_Set(0,fighterCounterCharge,sizeof(fighterCounterCharge));
    for(i=0;i<FIGHTER_COUNT;++i) fighterEvadeMode[i]=i&1;
    fighterDodgeMask=fighterCounterShots=0;
    volleyDelay=fighterShotMask=rearThreat=0;
    fighterKills=enemyFired=enemyHit=enemyDodged=0;
    playerShield=SHIELD_MAX;
    for(i=0;i<ENEMY_SHOTS;++i) enemyShots[i].life=0;
}

static volatile i16 hullSinYaw,hullCosYaw,hullSinPitch,hullCosPitch;
static volatile i16 hullX,hullY,hullZ,hullForward,hullProduct;

static void cacheCameraAngles(void)
{
    hullSinYaw=sy>>2;
    hullCosYaw=cy>>2;
    hullSinPitch=sp>>2;
    hullCosPitch=cp>>2;
}

/* Keep the legacy fixed-point rounding, sharing each right shift and
   using the R800 multiplier without per-product C argument setup. */
void transform(const Vec* world,Vec* view) __naked
{
    world; view;
    __asm
        push ix
        push de
        pop ix
        ld bc,(_ship)
        call hull_input$
        ld (_hullX),de
        ld bc,(_ship+2)
        call hull_input$
        ld (_hullY),de
        ld bc,(_ship+4)
        call hull_input$
        ld (_hullZ),de

        ld hl,(_hullX)
        ld bc,(_hullSinYaw)
        call hull_mul$
        ld (_hullProduct),hl
        ld hl,(_hullZ)
        ld bc,(_hullCosYaw)
        call hull_mul$
        ld de,(_hullProduct)
        add hl,de
        call hull_shift$
        ld (_hullForward),hl

        ld hl,(_hullX)
        ld bc,(_hullCosYaw)
        call hull_mul$
        ld (_hullProduct),hl
        ld hl,(_hullZ)
        ld bc,(_hullSinYaw)
        call hull_mul$
        ex de,hl
        ld hl,(_hullProduct)
        or a
        sbc hl,de
        ld 0(ix),l
        ld 1(ix),h

        ld hl,(_hullY)
        ld bc,(_hullCosPitch)
        call hull_mul$
        ld (_hullProduct),hl
        ld hl,(_hullForward)
        ld bc,(_hullSinPitch)
        call hull_mul$
        ex de,hl
        ld hl,(_hullProduct)
        or a
        sbc hl,de
        ld 2(ix),l
        ld 3(ix),h

        ld hl,(_hullY)
        ld bc,(_hullSinPitch)
        call hull_mul$
        ld (_hullProduct),hl
        ld hl,(_hullForward)
        ld bc,(_hullCosPitch)
        call hull_mul$
        ld de,(_hullProduct)
        add hl,de
        ld 4(ix),l
        ld 5(ix),h
        pop ix
        ret

    hull_input$:
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        push hl
        ex de,hl
        or a
        sbc hl,bc
        call hull_shift$
        ex de,hl
        pop hl
        ret
    hull_mul$:
        .db 0xed,0xc3
    hull_shift$:
        sra h
        rr l
        sra h
        rr l
        sra h
        rr l
        ret
    __endasm;
}

static Vec camera(Vec p)
{
    Vec result;
    transform(&p,&result);
    return result;
}
static void normalizeProjection(Vec* p)
{
    while(p->z>250 || p->x>250 || p->x<-250 || p->y>250 || p->y<-250) {
        p->x>>=1; p->y>>=1; p->z>>=1;
    }
}

Point project(Vec p)
{
    Point s;
    u16 scale;
    normalizeProjection(&p);
    scale=projectionScale((u8)p.z);
    s.x=CX+projectedOffset(p.x,scale);
    s.y=CY-projectedOffset(p.y,scale);
    return s;
}

static u8 outcode(Point p)
{
    return (p.x<0 ? 1 : p.x>255 ? 2 : 0) |
           (p.y<0 ? 4 : p.y>BOTTOM ? 8 : 0);
}

static i16 lineClipOffset(i16 axis,i16 other,i16 distance)
{
    /* Axis-aligned and 45-degree edges have exact integer offsets. */
    if(axis==other) return distance;
    if(axis==-other) return -distance;
    if(!axis) return 0;
    return ((i32)axis*distance)/other;
}

static void line(Point a, Point b, u8 color)
{
    u8 ca=outcode(a), cb=outcode(b), arg=0;
    i16 dx,dy;
    while(ca|cb) {
        Point p;
        u8 c=ca?ca:cb;
        if(ca&cb) return;
        if(c&12) {
            p.y=(c&4)?0:BOTTOM;
            p.x=a.x+lineClipOffset(b.x-a.x,b.y-a.y,p.y-a.y);
        } else {
            p.x=(c&1)?0:255;
            p.y=a.y+lineClipOffset(b.y-a.y,b.x-a.x,p.x-a.x);
        }
        if(ca) {a=p; ca=outcode(a);}
        else {b=p; cb=outcode(b);}
    }
    dx=b.x-a.x; dy=b.y-a.y;
    if(dx<0) {dx=-dx; arg|=VDP_ARG_DIX_LEFT;}
    if(dy<0) {dy=-dy; arg|=VDP_ARG_DIY_UP;}
    if(dy>dx) VDP_DrawLine(a.x,a.y+((u16)page<<8),dy,dx,color,arg|1,0);
    else VDP_DrawLine(a.x,a.y+((u16)page<<8),dx,dy,color,arg,0);
}

static void screenLine(i16 x,i16 y,i16 endX,i16 endY,u8 color)
{
    Point a={x,y}, b={endX,endY};
    line(a,b,color);
}

/* floor(n * 65536 / span), for 0 <= n < span <= 32767. */
static u16 nearFraction(u16 n,u16 span) __naked
{
    n; span;
    __asm
        ld bc,#0
        ld a,#16
    near_fraction_loop$:
        add hl,hl
        or a
        sbc hl,de
        jr nc,near_fraction_set$
        add hl,de
        or a
        jr near_fraction_shift$
    near_fraction_set$:
        scf
    near_fraction_shift$:
        rl c
        rl b
        dec a
        jr nz,near_fraction_loop$
        ld d,b
        ld e,c
        ret
    __endasm;
}

static u16 unsignedProductHigh(u16 value,u16 fraction) __naked
{
    value; fraction;
    __asm
        ld b,d
        ld c,e
        .db 0xed,0xc3
        ret
    __endasm;
}

static i16 clipOffset(i16 delta,i16 nearDistance,i16 span,u16 fraction)
{
    u16 magnitude, quotient;
    if(delta==(-32767-1)) return signedProduct(delta,nearDistance)/span;
    magnitude=delta<0?-delta:delta;
    quotient=unsignedProductHigh(magnitude,fraction);
    /* The truncated fraction can underestimate the exact quotient by one. */
    if(quotient<magnitude &&
       signedProduct(quotient+1,span)<=signedProduct(magnitude,nearDistance))
        ++quotient;
    return delta<0?-(i16)quotient:(i16)quotient;
}

static void nearPoint(Vec* point,const Vec* a,const Vec* b)
{
    i16 n=NEAR-a->z, d=b->z-a->z;
    if(n==d) {
        *point=*b;
        return;
    }
    {
        u16 fraction=nearFraction(n,d);
        point->x=a->x+clipOffset(b->x-a->x,n,d,fraction);
        point->y=a->y+clipOffset(b->y-a->y,n,d,fraction);
    }
    point->z=NEAR;
}

typedef struct { i32 x, step; u8 first, end; } GridEdge;

/* Preserve the 32-bit result, using a narrow division when the numerator fits. */
i32 signedDot(const Vec* v,const i16* row);

static bool facing(u8 i,const Vec* eye)
{
    const Vec* n=&faceNormal[i];
    return signedDot(eye,&n->x)>facePlane[i];
}

static void loadRomAssets(void)
{
    u8 biosSlot=Sys_GetPageSlot(0);
    Sys_SetPage0Slot(g_ROMSlotID);
    Mem_Copy(romFaces,faces,sizeof(faces));
    Mem_Copy(romHullTrim,hullTrim,sizeof(hullTrim));
    Mem_Copy(romStars,stars,sizeof(stars));
    Mem_Copy(romFarScale,farScale,sizeof(farScale));
    Mem_Copy(&romFlightVisuals,&flightVisuals,sizeof(flightVisuals));
    Geo3D_LoadPlayer(playerVertices,PLAYER_VERTEX_COUNT,playerFaces,PLAYER_FACE_COUNT);
    Geo3D_LoadInterceptor(interceptorModel,INTERCEPTOR_VERTICES,interceptorFaces,INTERCEPTOR_FACES);
    Geo3D_LoadRock(rockMesh,ROCK_VERTICES,rockFaces,ROCK_FACES);
    rebuildHull();
    Sys_SetPage0Slot(biosSlot);
    EnableInterrupt();
}

i32 signedDot(const Vec* v,const i16* row) __naked
{
    v; row;
    __asm
        push ix
        push iy
        push hl
        pop ix
        push de
        pop iy
        ld e,0(iy)
        ld d,1(iy)
        ld a,e
        or d
        jr z,camera_dot_no_x$
        ld l,0(ix)
        ld h,1(ix)
        call _signedProduct
        jr camera_dot_y$
    camera_dot_no_x$:
        ld hl,#0
        ld de,#0
    camera_dot_y$:
        ld a,2(iy)
        or 3(iy)
        jr z,camera_dot_z$
        push hl
        push de
        ld l,2(ix)
        ld h,3(ix)
        ld e,2(iy)
        ld d,3(iy)
        call _signedProduct
        ex de,hl
        pop bc
        add hl,bc
        ex de,hl
        pop bc
        adc hl,bc
    camera_dot_z$:
        ld a,4(iy)
        or 5(iy)
        jr z,camera_dot_done$
        push hl
        push de
        ld l,4(ix)
        ld h,5(ix)
        ld e,4(iy)
        ld d,5(iy)
        call _signedProduct
        ex de,hl
        pop bc
        add hl,bc
        ex de,hl
        pop bc
        adc hl,bc
    camera_dot_done$:
        pop iy
        pop ix
        ret
    __endasm;
}

i16 cameraDot(const Vec* v,const i16* row) __naked
{
    v; row;
    __asm
        call _signedDot
        ; Keep bits 14?29 of the signed 32-bit sum, matching the C shift.
        sla d
        adc hl,hl
        sla d
        adc hl,hl
        ex de,hl
        ret
    __endasm;
}

static void calculateResidentView(void)
{
    /* Camera yaw followed by pitch. The Geo3D coefficients are Q2.14. */
    viewMatrix[0]=cy*64;
    viewMatrix[1]=0;
    viewMatrix[2]=-sy*64;
    viewMatrix[3]=-(signedProduct(sy,sp)>>2);
    viewMatrix[4]=cp*64;
    viewMatrix[5]=-(signedProduct(cy,sp)>>2);
    viewMatrix[6]=signedProduct(sy,cp)>>2;
    viewMatrix[7]=sp*64;
    viewMatrix[8]=signedProduct(cy,cp)>>2;
    viewTranslation.x=-cameraDot(&ship,viewMatrix);
    viewTranslation.y=-cameraDot(&ship,viewMatrix+3);
    viewTranslation.z=-cameraDot(&ship,viewMatrix+6);
}

static bool sendHullQuad(const Vec* vertices,u8 color)
{
    if(!Geo3D_DrawHullQuad(vertices,color)) {
        geoFault=true;
        return false;
    }
    return true;
}

static bool drawDirectFace(const Vec* source,u8 color,u8 visible)
{
    Vec clipped[6];
    u8 i,n=0,bit=1;
    if(visible==15) return sendHullQuad(source,color);
    for(i=0;i<4;++i) {
        const Vec* a=&source[i];
        const Vec* b=&source[(i+1)&3];
        bool front=(visible&bit)!=0;
        bit=bit==8?1:bit<<1;
        if(front) clipped[n++]=*a;
        if(front!=((visible&bit)!=0)) {
            if(front) nearPoint(&clipped[n],b,a);
            else nearPoint(&clipped[n],a,b);
            ++n;
        }
    }
    if(n<3) return true;
    ++nearClippedFaces;
    if(n==3) clipped[3]=clipped[2];
    if(!sendHullQuad(clipped,color)) return false;
    if(n>4) {
        Vec tail[4];
        tail[0]=clipped[0];
        tail[1]=clipped[3];
        tail[2]=clipped[4];
        tail[3]=clipped[n-1];
        if(!sendHullQuad(tail,color)) return false;
    }
    return true;
}

static bool drawResidentFace(u8 slot)
{
    u8 skipped=Geo3D_DrawResidentHullQuad(slot);
    if(skipped==255) {
        geoFault=true;
        return false;
    }
    if(skipped) {
        Vec cameraFace[4];
        const Vec* vertices[4];
        u8 index=slot-1, color;
        u8 i,visible=0,bit=1;
        /* Only compute lateral coordinates for quads that reach the near plane. */
        for(i=0;i<4;++i) {
            vertices[i]=index<FACE_COUNT?&hull[faces[index].v[i]]:
                                          &hullTrim[index-FACE_COUNT].vertex[i];
            cameraFace[i].z=cameraDot(vertices[i],viewMatrix+6)+viewTranslation.z;
            if(cameraFace[i].z>=NEAR) visible|=bit;
            bit<<=1;
        }
        if(!visible) return true;
        for(i=0;i<4;++i) {
            cameraFace[i].x=cameraDot(vertices[i],viewMatrix)+viewTranslation.x;
            cameraFace[i].y=cameraDot(vertices[i],viewMatrix+3)+viewTranslation.y;
        }
        color=index<FACE_COUNT?faces[index].color:hullTrim[index-FACE_COUNT].color;
        Geo3D_SetIdentity();
        Geo3D_SelectHullQuad(0);
        if(!drawDirectFace(cameraFace,color,visible)) return false;
        Geo3D_SetMatrix(viewMatrix,&viewTranslation);
    }
    return true;
}

static Vec detachedCenter(u8 index,u8 age)
{
    Vec center=faceCenter[index];
    center.x+=facePart[index]==PART_PORT_FIN?-(i16)age*6:(i16)age*6;
    center.y+=(i16)age*3;
    center.z+=(i16)age*4;
    return center;
}

bool drawWorldQuad(const Vec* world,u8 color)
{
    Vec cameraFace[4];
    u8 i,visible=0,bit=1;
    for(i=0;i<4;++i) {
        cameraFace[i].z=cameraDot(world,viewMatrix+6)+viewTranslation.z;
        cameraFace[i].x=cameraDot(world,viewMatrix)+viewTranslation.x;
        cameraFace[i].y=cameraDot(world,viewMatrix+3)+viewTranslation.y;
        ++world;
        if(cameraFace[i].z>=NEAR) visible|=bit;
        bit<<=1;
    }
    if(!visible) return true;
    Geo3D_SetIdentity();
    Geo3D_SelectHullQuad(0);
    if(!drawDirectFace(cameraFace,color,visible)) return false;
    Geo3D_SetMatrix(viewMatrix,&viewTranslation);
    return true;
}

static bool drawScorch(u8 slot)
{
    u8 skipped=Geo3D_DrawScorch(slot);
    if(skipped==255) {
        geoFault=true;
        return false;
    }
    return !skipped || drawWorldQuad(scorches[slot],0);
}

static bool drawMovingFace(u8 index,u8 age)
{
    bool falling=facePart[index]==PART_BRIDGE;
    const Vec* pivot=falling?&flightVisuals.partMarkers[PART_BRIDGE]:&faceCenter[index];
    Vec center,world[4];
    u8 angle,i;
    i16 s,c;
    if(falling) {
        center=*pivot;
        center.y-=(i16)age*8;
        angle=age*5;
    } else {
        center=detachedCenter(index,age);
        angle=(facePart[index]==PART_PORT_FIN?-age:age)*12;
    }
    s=flightVisuals.sine[angle>>2]; c=flightVisuals.sine[((angle>>2)+16)&63];
    for(i=0;i<4;++i) {
        const Vec* vertex=&hull[faces[index].v[i]];
        i16 x=vertex->x-pivot->x,y=vertex->y-pivot->y;
        world[i].x=center.x+((signedProduct(x,c)-signedProduct(y,s))>>8);
        world[i].y=center.y+((signedProduct(x,s)+signedProduct(y,c))>>8);
        if(falling && world[i].y<34) world[i].y=34;
        world[i].z=center.z+vertex->z-pivot->z;
    }
    return drawWorldQuad(world,c<0?6:faces[index].color);
}

static void drawEngineJet(u8 part)
{
    u8 fire=engineFire[part];
    u8 length=22+(frames&7);
    Vec world=flightVisuals.partMarkers[part],eye;
    Point root,tip;
    if(ship.z<=world.z || (!fire && !armor[part])) return;
    if(!fire && armor[part]<=3) {
        if((frames+part*4)&4) return;
        length-=14;
    }
    eye=camera(world);
    if(eye.z<NEAR) return;
    root=project(eye);
    world.z+=fire?(fire>8?(ENGINE_FIRE_FRAMES-fire)*16+24:fire*12):length;
    eye=camera(world);
    if(eye.z<NEAR) return;
    tip=project(eye);
    line(root,tip,fire?15:13);
    root.x-=2;
    --root.y;
    line(root,tip,fire?15:4);
    root.x+=4;
    line(root,tip,fire?11:7);
    VDP_CommandWait();
}

static void rollWreck(Vec* eye)
{
    u8 row,angle=(BLAST_FRAMES+1-wreckBlast)*4;
    i16 s=flightVisuals.sine[angle>>2],c=flightVisuals.sine[((angle>>2)+16)&63];
    eye->x=(signedProduct(ship.x,c)+signedProduct(ship.y,s))>>8;
    eye->y=(signedProduct(ship.y,c)-signedProduct(ship.x,s))>>8;
    for(row=0;row<9;row+=3) {
        i16 x=viewMatrix[row],y=viewMatrix[row+1];
        viewMatrix[row]=(signedProduct(x,c)+signedProduct(y,s))>>8;
        viewMatrix[row+1]=(signedProduct(y,c)-signedProduct(x,s))>>8;
    }
    Geo3D_SetMatrix(viewMatrix,&viewTranslation);
}

static void drawResidentHull(void)
{
    u8 i,n=0;
    Vec rolledEye=ship;
    u8 flare=bridgeLife>BRIDGE_DROP_FRAMES && bridgeLife<=10?(bridgeLife==9?15:10):0;
    bool hullVisible=stage!=STAGE_CLEAR && (!wreckBlast || wreckBlast>BLAST_BREAKUP);
    if(wreckBlast>BLAST_BREAKUP) rollWreck(&rolledEye);
    if(viewTranslation.z<NEAR) {
        Vec furthest;
        /* Q2.14 rotation entries have magnitude at most 1. The generated
           bound includes both the main hull and its trim vertices. */
        if(viewTranslation.z<NEAR-HULL_DEPTH_BOUND) hullVisible=false;
        else {
            furthest.x=viewMatrix[6]<0?hullLow.x:hullHigh.x;
            furthest.y=viewMatrix[7]<0?hullLow.y:hullHigh.y;
            furthest.z=viewMatrix[8]<0?hullLow.z:hullHigh.z;
            if(cameraDot(&furthest,viewMatrix+6)+viewTranslation.z<NEAR)
                hullVisible=false;
        }
    }
    if(!hullVisible && !finLife[0] && !finLife[1]) return;
    for(i=0;i<FACE_COUNT;++i) {
        const Vec* center=&faceCenter[i];
        Vec detached;
        i16 depth;
        u8 at,part=facePart[i];
        if(part==PART_PORT_FIN || part==PART_STARBOARD_FIN) {
            u8 life=finLife[part-PART_PORT_FIN];
            if(life && life<=FIN_DRIFT_FRAMES) {
                detached=detachedCenter(i,FIN_DRIFT_FRAMES-life);
                center=&detached;
            } else if(!hullVisible || (!life && !armor[part])) continue;
        } else if(!hullVisible || (part==PART_BRIDGE && !armor[part] && !bridgeLife) ||
                  !facing(i,&rolledEye)) continue;
        if(!Geo3D_ProjectDepth(center,&depth)) {
            geoFault=true;
            return;
        }
        at=n++;
        while(at && faceDepth[at-1]<depth) {
            faceDepth[at]=faceDepth[at-1];
            faceOrder[at]=faceOrder[at-1];
            --at;
        }
        faceDepth[at]=depth;
        faceOrder[at]=i;
    }
    for(i=0;i<n;++i) {
        u8 index=faceOrder[i],part=facePart[index],j;
        if(part==PART_PORT_FIN || part==PART_STARBOARD_FIN) {
            u8 life=finLife[part-PART_PORT_FIN];
            if(life && life<=FIN_DRIFT_FRAMES) {
                if(!drawMovingFace(index,FIN_DRIFT_FRAMES-life)) return;
                continue;
            }
        }
        if(part==PART_BRIDGE && bridgeLife && bridgeLife<=BRIDGE_DROP_FRAMES) {
            if(!drawMovingFace(index,BRIDGE_DROP_FRAMES+1-bridgeLife)) return;
            continue;
        }
        if(!drawResidentFace(index+1)) return;
        if(flare && index==BRIDGE_REAR_FACE && !drawWorldQuad(flightVisuals.rearVent,flare)) return;
        for(j=trimStart[index];j<trimStart[index+1];++j) {
            if(j==BRIDGE_DECK_LIGHT && !armor[PART_BRIDGE] && bridgeLife<=BRIDGE_DROP_FRAMES)
                continue;
            if(part==PART_BRIDGE && bridgeLife) {
                if(j==BRIDGE_WINDOW_LEFT || (j==BRIDGE_WINDOW_RIGHT && bridgeLife<=13))
                    continue;
                if(flare) {
                    if(!drawWorldQuad(hullTrim[j].vertex,flare)) return;
                    continue;
                }
            }
            if(part<=PART_STARBOARD_ENGINE && !armor[part] && j+1==trimStart[index+1])
                break;
            if(!drawResidentFace(FACE_COUNT+j+1))
                return;
        }
        if(scorchMask[index]) {
            u8 mask=scorchMask[index];
            j=(part==PART_HULL?PART_COUNT:part)*2;
            if((mask&1) && !drawScorch(j)) return;
            if((mask&2) && !drawScorch(j+1)) return;
        }
        if(part<=PART_STARBOARD_ENGINE && trimStart[index]!=trimStart[index+1])
            drawEngineJet(part);
    }
    ++residentFrames;
}

static i16 limit(i16 v,i16 lo,i16 hi)
{
    if(v<lo) return lo;
    if(v>hi) return hi;
    return v;
}

static i16 approachSpeed(i16 speed,i16 goal,i16 acceleration)
{
    return speed+limit(goal-speed,-acceleration,acceleration);
}

/* Conservative safety volume leaves clearance around the hull. */
static bool missionBank(u8 action,void* data);

static bool inside(Vec p)
{
    if(mission==2) return missionBank(MISSION_SOLID,&p);
    return p.x>-110 && p.x<110 && p.y>-54 && p.y<90 && p.z>-210 && p.z<195;
}

static i8 targetShip(const Vec* origin,const Vec* ray,i16 best,i16* contact,bool aftShot)
{
    u8 biosSlot=Sys_GetPageSlot(0);
    i8 result;
    Sys_SetPage0Slot(g_ROMSlotID);
    result=targetShipBanked(origin,ray,best,contact,aftShot);
    Sys_SetPage0Slot(biosSlot);
    EnableInterrupt();
    return result;
}

static void updateStage(void)
{
    u8 i;
    if(impactLife) --impactLife;
    if(!playerShield) {
        stage=STAGE_LOST;
    } else if(stage==WAVE && fighterKills==FIGHTER_COUNT) {
        stage=BELT;
    } else if(stage==BELT) {
        if(ship.z>=-920 && ship.z<=-550) beltEntered=true;
        for(i=0;i<ASTEROIDS;++i) if(rockMask&(1<<i)) {
            const Vec* rock=&flightVisuals.rocks[i];
            i16 x=ship.x-rock->x,y=ship.y-rock->y,z=ship.z-rock->z;
            if(x>-31 && x<31 && y>-31 && y<31 && z>-31 && z<31) {
                rockMask&=~(1<<i);
                ++rockImpacts;
                impactPosition=*rock;
                impactLife=8;
                if(--playerShield==0) stage=STAGE_LOST;
                break;
            }
        }
        if(stage==BELT && beltEntered && ship.z>-419) stage=ASSAULT;
    }
}

i16 sinAngle(u8 angle)
{
    u8 index=angle>>2;
    i16 a=flightVisuals.sine[index], b=flightVisuals.sine[(index+1)&63];
    return a+((b-a)*(angle&3))/4;
}

static i8 ease(i8 current,i8 desired)
{
    if(current<desired) return current+1;
    if(current>desired) return current-1;
    return current;
}

bool canHitFighter(const Vec* view)
{
    return view->z>34 && view->z<600 &&
           view->x>=-14 && view->x<=14 && view->y>=-10 && view->y<=10 &&
           (ship.z<-208 || ship.z>195 || ship.x<-107 || ship.x>107 || ship.y>83 || ship.y<-48);
}

bool launchEnemyShot(const Vec* pos)
{
    Vec delta={ship.x-pos->x,ship.y-pos->y,ship.z-pos->z};
    u8 i;
    if(delta.x<-380 || delta.x>380 || delta.y<-300 || delta.y>300 ||
       delta.z<-410 || delta.z>410) return false;
    for(i=0;i<ENEMY_SHOTS;++i) if(!enemyShots[i].life) {
        EnemyShot* shot=&enemyShots[i];
        shot->pos=(Vec){pos->x*16,pos->y*16,pos->z*16};
        shot->step=(Vec){delta.x*16/SHOT_LIFE,delta.y*16/SHOT_LIFE,delta.z*16/SHOT_LIFE};
        shot->life=SHOT_LIFE;
        ++enemyFired;
        return true;
    }
    return false;
}

static void updateShipGun(void)
{
    u8 sector=GUN_COUNT;
    if(ship.y>-160 && ship.y<195) {
        if(ship.z>=-460 && ship.z<-165 && ship.x>-142 && ship.x<142)
            sector=GUN_BOW;
        else if(ship.z>=-215 && ship.z<185) {
            if(ship.x<=-108 && ship.x>-365) sector=GUN_PORT;
            if(ship.x>=108 && ship.x<365) sector=GUN_STARBOARD;
        }
    }
    if(partsDestroyed==PART_COUNT || sector==GUN_COUNT || !gunArmor[sector]) {
        gunCharge=0;
        return;
    }
    if(sector!=gunSide) gunCharge=0;
    gunSide=sector;
    if(gunCharge) {
        --gunCharge;
        if(!gunCharge || (sector!=GUN_BOW && gunCharge==5)) {
            launchEnemyShot(&shipGun[gunSide]);
            if(!gunCharge) volleyDelay=sector==GUN_BOW?48:24;
        }
        return;
    }
    if(!volleyDelay) gunCharge=sector==GUN_BOW?18:11;
}

static void advanceEnemyShots(void)
{
    u8 i;
    for(i=0;i<ENEMY_SHOTS;++i) {
        EnemyShot* shot=&enemyShots[i];
        Vec delta;
        if(!shot->life) continue;
        shot->pos.x+=shot->step.x;
        shot->pos.y+=shot->step.y;
        shot->pos.z+=shot->step.z;
        --shot->life;
        if(mission==2 && missionBank(MISSION_COVER,shot)) {
            shot->life=0;
            continue;
        }
        delta=(Vec){(shot->pos.x>>4)-ship.x,(shot->pos.y>>4)-ship.y,(shot->pos.z>>4)-ship.z};
        if(delta.x>=-12 && delta.x<=12 && delta.y>=-12 && delta.y<=12 &&
           delta.z>=-12 && delta.z<=12) {
            shot->life=0;
            if(playerShield) {
                --playerShield;
                ++enemyHit;
            }
        } else if(!shot->life) ++enemyDodged;
    }
}

u8 headingTo(i16 dx,i16 dz)
{
    u16 x=dx<0?-dx:dx,z=dz<0?-dz:dz;
    if(x<=(z>>1)) return dz<=0?0:4;
    if(z<=(x>>1)) return dx>=0?2:6;
    if(dx>=0) return dz<0?1:3;
    return dz<0?7:5;
}

const i8 fighterStepX[8]={0,14,20,14,0,-14,-20,-14};
const i8 fighterStepZ[8]={-20,-14,0,14,20,14,0,-14};

static void flyInterceptor(Fighter* fighter,u8 index)
{
    static const i8 lane[FIGHTER_COUNT]={0,-45,44};
    static const i8 altitude[FIGHTER_COUNT]={-14,13,48};
    Vec* pos=&fighter->pos;
    FighterVelocity* velocity=&fighterVelocity[index];
    i16 dx=ship.x-pos->x,dz=ship.z-pos->z,dy=ship.y-pos->y;
    u16 x=dx<0?-dx:dx,z=dz<0?-dz:dz;
    u16 distance=x>z?x:z;
    u8 bearing=headingTo(dx,dz);
    i8 bankGoal=0;
    u8 maneuver=fighterManeuver[index];
    bool counter=false;
    i16 forward=mul8(-dx,sy)+mul8(-dz,cy);
    if(maneuver) {
        if(!--fighterManeuver[index]) fighterRecover[index]=FIGHTER_RECOVERY_FRAMES;
        if(maneuver>42 && fighterEvadeMode[index]) dy=96;
        counter=maneuver<=42 && forward<-65 && distance>=88 && distance<=305;
    } else if(fighterRecover[index]) --fighterRecover[index];
    /* Pass across the nose after a merge. Never wait indefinitely astern. */
    if(!maneuver && distance<78 && forward>=0 && !fighter->breakaway)
        fighter->breakaway=5+index*2;
    if(!counter && maneuver<=42 && (forward<0 || maneuver)) {
        i16 lead=maneuver?-155:240;
        dx+=mul8(sy,lead);
        dz+=mul8(cy,lead);
    }
    if(fighter->breakaway) {
        --fighter->breakaway;
        dy=index==0?-36:36;
    } else {
        u8 desired=counter?bearing:
                   maneuver>42?fighterEvadeHeading[index]:
                   headingTo(dx+(maneuver?0:lane[index]),dz);
        u8 turn=(desired-fighter->heading)&7;
        if(turn) bankGoal=turn<=4?-34:34;
        if(turn && !((frames+index)&1))
            fighter->heading=(fighter->heading+(turn<=4?1:7))&7;
        dy+=altitude[index];
    }
    {
        i8 stepX=fighterStepX[fighter->heading],stepZ=fighterStepZ[fighter->heading];
        i16 nextX,nextY,nextZ;
        if(!fighter->breakaway && forward>0 && !maneuver && distance<145) {
            stepX/=2;
            stepZ/=2;
        }
        velocity->x=approachSpeed(velocity->x,stepX,maneuver>42?12:4);
        velocity->y=approachSpeed(velocity->y,
                                  limit(dy,-14,maneuver>42 && fighterEvadeMode[index]?22:14),
                                  maneuver>42 && fighterEvadeMode[index]?14:3);
        velocity->z=approachSpeed(velocity->z,stepZ,maneuver>42?12:4);
        nextX=limit(pos->x+velocity->x,-1380,1380);
        nextY=limit(pos->y+velocity->y,-950,950);
        nextZ=limit(pos->z+velocity->z,-1380,1380);
        if(nextX>-153 && nextX<153 && nextZ>-246 && nextZ<232 &&
           nextY>-78 && nextY<117) {
            /* Climb or dive around the hull before advancing again. */
            velocity->y=approachSpeed(velocity->y,pos->y>=0?14:-14,5);
            nextY=pos->y+velocity->y;
        } else {
            pos->x=nextX;
            pos->z=nextZ;
        }
        pos->y=nextY;
    }
    fighterBank[index]=approachSpeed(fighterBank[index],bankGoal,11);
    fighterPitch[index]=approachSpeed(fighterPitch[index],velocity->y*2,5);
    {
        u8 offNose=(bearing-fighter->heading)&7;
        bool ready=(!maneuver || counter) && !fighter->breakaway && distance>=88 && distance<=305 &&
                   (offNose<=1 || offNose==7);
        dy=ship.y-pos->y;
        if(!counter) fighterCounterCharge[index]=0;
        else if(!fighterCounterCharge[index]) fighterCounterCharge[index]=COUNTER_WARNING_FRAMES+1;
        else if(fighterCounterCharge[index]>1) --fighterCounterCharge[index];
        fighter->threatening=counter;
        if(ready && (forward>=0 || counter) && dy>=-88 && dy<=88) {
            if(fighter->attackDelay) --fighter->attackDelay;
            fighter->threatening=counter || fighter->attackDelay<=8;
            if(playerShield && !volleyDelay && !fighter->attackDelay &&
               (!counter || fighterCounterCharge[index]==1) &&
               launchEnemyShot(pos)) {
                fighterShotMask|=1<<index;
                if(counter) {
                    ++fighterCounterShots;
                    fighterCounterCharge[index]=0;
                    fighterManeuver[index]=0;
                    fighterRecover[index]=FIGHTER_RECOVERY_FRAMES;
                }
                fighter->attackDelay=28;
                fighter->threatening=false;
                volleyDelay=VOLLEY_GAP;
            }
        } else if(fighter->attackDelay<8) fighter->attackDelay=8;
    }
}

static void checkIncomingRounds(Fighter* fighter,u8 index)
{
    u8 i;
    if(fighterManeuver[index] || fighterRecover[index]) return;
    for(i=0;i<PLAYER_ROUNDS;++i) if(rounds[i].life) {
        const EnemyShot* round=&rounds[i];
        i16 x=fighter->pos.x-round->pos.x;
        i16 y=fighter->pos.y-round->pos.y;
        i16 z=fighter->pos.z-round->pos.z;
        u8 step;
        for(step=0;step<3;++step) {
            x-=round->step.x;
            y-=round->step.y;
            z-=round->step.z;
            if(x<-56 || x>56 || y<-36 || y>36 || z<-56 || z>56) continue;
            fighterEvadeMode[index]^=1;
            fighterEvadeHeading[index]=(fighter->heading+
                (fighterEvadeMode[index]?0:index&1?2:6))&7;
            if(!fighterEvadeMode[index])
                fighter->heading=(fighter->heading+(index&1?1:7))&7;
            fighterManeuver[index]=52;
            fighter->breakaway=0;
            fighterDodgeMask|=fighterEvadeMode[index]?2:1;
            return;
        }
    }
}

static void updateInterceptors(void)
{
    u8 i;
    advanceEnemyShots();
    if(volleyDelay) --volleyDelay;
    for(i=0;i<FIGHTER_COUNT;++i){
        Fighter* fighter=&fighters[i];
        if(fighter->armor) {
            checkIncomingRounds(fighter,i);
            flyInterceptor(fighter,i);
        }
        else if(fighter->burstLife) {
            const FighterVelocity* velocity=&fighterVelocity[i];
            fighter->pos.x+=velocity->x;
            fighter->pos.y+=velocity->y;
            fighter->pos.z+=velocity->z;
            --fighter->burstLife;
        }
    }
}

static i16 driftAxis(i16 position,i16* fraction,i16* velocity,i16 bound)
{
    i16 step=*fraction+*velocity;
    i16 next=position+(step>>4);
    if(next<-bound || next>bound) {
        *fraction=0;
        *velocity=0;
        return limit(next,-bound,bound);
    }
    *fraction=step&15;
    return next;
}

static void driftPlayer(void)
{
    Vec next;
    next.x=driftAxis(ship.x,&shipFraction.x,&shipVelocity.x,1300);
    next.y=driftAxis(ship.y,&shipFraction.y,&shipVelocity.y,900);
    next.z=driftAxis(ship.z,&shipFraction.z,&shipVelocity.z,1300);
    if(!inside(next)) ship=next;
    else {
        /* Slide along the safety volume, cancelling only blocked motion. */
        if(!inside((Vec){next.x,ship.y,ship.z})) ship.x=next.x;
        else shipFraction.x=shipVelocity.x=0;
        if(!inside((Vec){ship.x,next.y,ship.z})) ship.y=next.y;
        else shipFraction.y=shipVelocity.y=0;
        if(!inside((Vec){ship.x,ship.y,next.z})) ship.z=next.z;
        else shipFraction.z=shipVelocity.z=0;
    }
}

static void flyPlayer(void)
{
    i16 strafe=Keyboard_IsKeyPressed(KEY_D)-Keyboard_IsKeyPressed(KEY_A);
    i16 lift=Keyboard_IsKeyPressed(KEY_W)-Keyboard_IsKeyPressed(KEY_S);
    i16 speed;
    playerBank=approachSpeed(playerBank,strafe?-strafe*60:-limit(yawRate,-2,2)*30,6);
    cruiseSpeed=limit(cruiseSpeed+Keyboard_IsKeyPressed(KEY_E)-Keyboard_IsKeyPressed(KEY_F),4,15);
    speed=(i16)cruiseSpeed<<4;
    shipDrive.x=approachSpeed(shipDrive.x,mul8(mul8(sy,cp),speed),18);
    shipDrive.y=approachSpeed(shipDrive.y,mul8(sp,speed),18);
    shipDrive.z=approachSpeed(shipDrive.z,mul8(mul8(cy,cp),speed),18);
    if(Keyboard_IsKeyPressed(KEY_X)) {
        shipDrift.x=approachSpeed(shipDrift.x,0,48);
        shipDrift.y=approachSpeed(shipDrift.y,0,48);
        shipDrift.z=approachSpeed(shipDrift.z,0,48);
    } else {
        if(strafe>0) {shipDrift.x+=cy/8; shipDrift.z-=sy/8;}
        if(strafe<0) {shipDrift.x-=cy/8; shipDrift.z+=sy/8;}
        shipDrift.x=limit(shipDrift.x,-192,192);
        shipDrift.y=limit(shipDrift.y+lift*32,-176,176);
        shipDrift.z=limit(shipDrift.z,-192,192);
    }
    shipVelocity.x=shipDrive.x+shipDrift.x;
    shipVelocity.y=shipDrive.y+shipDrift.y;
    shipVelocity.z=shipDrive.z+shipDrift.z;
    driftPlayer();
    throttle=cruiseSpeed;
}

void drawAsteroids(void);

static bool missionBank(u8 action,void* data)
{
    u8 biosSlot=Sys_GetPageSlot(0);
    bool result;
    Sys_SetPage0Slot(g_ROMSlotID);
    if(action==MISSION_DRAW && mission==1) {
        drawAsteroids();
        result=false;
    } else result=missionAction(action,data);
    Sys_SetPage0Slot(biosSlot);
    EnableInterrupt();
    return result;
}

static void nextMission(void)
{
    if(mission==3) {
        stage=STAGE_CLEAR;
        return;
    }
    ++mission;
    hudStage[0]=hudStage[1]=255;
    ship=(Vec){0,0,-490};
    skyOrigin=ship;
    shipDrift=shipFraction=(Vec){0,0,0};
    shipDrive=shipVelocity=(Vec){0,0,128};
    yaw=pitch=yawRate=pitchRate=0;
    playerShield=SHIELD_MAX;
    rounds[0].life=rounds[1].life=0;
    enemyShots[0].life=enemyShots[1].life=0;
    missionBank(MISSION_SETUP,0);
}

static void finishAssault(void)
{
    if(wreckBlast) {
        if(!--wreckBlast) nextMission();
        return;
    }
    if(partsDestroyed==PART_COUNT &&
       finLife[0]<=FIN_DRIFT_FRAMES-8 && finLife[1]<=FIN_DRIFT_FRAMES-8 &&
       !engineFire[0] && !engineFire[1] && !bridgeLife) {
        wreckBlast=BLAST_FRAMES;
        impactLife=0;
        enemyShots[0].life=enemyShots[1].life=0;
    }
}

/* The swept ray covers exactly one frame of movement, including objects
   thinner than the travel distance. */
static bool roundHits(const EnemyShot* round,const Vec* target,i16 width,i16 height)
{
    u8 biosSlot=Sys_GetPageSlot(0);
    bool result;
    Sys_SetPage0Slot(g_ROMSlotID);
    result=roundHitsBanked(&round->pos,&round->step,target,width,height);
    Sys_SetPage0Slot(biosSlot);
    EnableInterrupt();
    return result;
}

static bool rockInSight(void)
{
    EnemyShot probe={ship,{gunStep.x*8,gunStep.y*8,gunStep.z*8},0};
    u8 i;
    for(i=0;i<ASTEROIDS;++i)
        if((rockMask&(1<<i)) && roundHits(&probe,&flightVisuals.rocks[i],28,28))
            return true;
    return false;
}

static void hitShipPart(u8 hit)
{
    if(hit>=PART_COUNT) {
        u8 gun=hit-PART_COUNT;
        if(gun<GUN_COUNT) {
            impactPosition=shipGun[gun];
            impactLife=--gunArmor[gun]?5:16;
            if(!gunArmor[gun] && gunSide==gun) gunCharge=0;
        }
        return;
    }
    ++hits;
    impactPosition=flightVisuals.partMarkers[hit];
    impactLife=5;
    if(--armor[hit]) return;
    ++partsDestroyed;
    partHitMask|=1<<hit;
    if(hit==PART_PORT_FIN || hit==PART_STARBOARD_FIN) {
        finLife[hit-PART_PORT_FIN]=FIN_EFFECT_FRAMES;
        impactPosition.x=hit==PART_PORT_FIN?-88:88;
        impactPosition.y=7;
        impactPosition.z=151;
        impactLife=10;
    } else if(hit<=PART_STARBOARD_ENGINE) {
        engineFire[hit]=ENGINE_FIRE_FRAMES;
        impactLife=0;
    } else {
        bridgeLife=BRIDGE_EFFECT_FRAMES;
        impactLife=0;
    }
    if(partsDestroyed==PART_COUNT) finishAssault();
}

static void fireRound(void)
{
    u8 i;
    for(i=0;i<PLAYER_ROUNDS;++i) if(!rounds[i].life) {
        EnemyShot* round=&rounds[i];
        round->pos=ship;
        roundFromAft[i]=ship.z>=ENGINE_ATTACK_Z;
        /* Fire along the sight presented on the preceding display page. */
        round->step=gunStep;
        round->life=15;
        flash=2;
        cooldown=6;
        return;
    }
}

static void advanceRounds(void)
{
    u8 i,j;
    for(i=0;i<PLAYER_ROUNDS;++i) if(rounds[i].life) {
        EnemyShot* round=&rounds[i];
        --round->life;
        if(stage==WAVE || mission>1) {
            for(j=0;j<FIGHTER_COUNT;++j) {
                Fighter* fighter=&fighters[j];
                if(fighter->armor && roundHits(round,&fighter->pos,19,12)) {
                    if(!--fighter->armor) {
                        ++fighterKills;
                        fighter->burstLife=FIGHTER_WRECK_TIME;
                    }
                    round->life=0;
                    break;
                }
            }
        }
        if(mission>1) {
            if(round->life && missionBank(MISSION_ROUND,round)) round->life=0;
        } else if(stage==BELT) {
            for(j=0;j<ASTEROIDS;++j) if((rockMask&(1<<j)) && roundHits(round,&flightVisuals.rocks[j],28,28)) {
                rockMask&=~(1<<j);
                ++rocksDestroyed;
                impactPosition=flightVisuals.rocks[j];
                impactLife=8;
                round->life=0;
                break;
            }
        } else if(stage==ASSAULT && partsDestroyed<PART_COUNT) {
            i16 depth;
            i8 hit=targetShip(&round->pos,&round->step,257,&depth,roundFromAft[i]);
            if(hit>=0) {
                hitShipPart(hit);
                if((hit<PART_COUNT && armor[hit]) || hit==PART_COUNT+GUN_COUNT) {
                    u8 part=hit<PART_COUNT?hit:PART_HULL;
                        u8 biosSlot=Sys_GetPageSlot(0);
                        Sys_SetPage0Slot(g_ROMSlotID);
                    scarHull(part,&round->pos,&round->step,depth,hit<PART_COUNT?armor[hit]:0);
                        Sys_SetPage0Slot(biosSlot);
                    EnableInterrupt();
                }
                round->life=0;
            }
        }
        round->pos.x+=round->step.x;
        round->pos.y+=round->step.y;
        round->pos.z+=round->step.z;
    }
}

static void update(void)
{
    u8 priorStage;
    if(finLife[0]) --finLife[0];
    if(finLife[1]) --finLife[1];
    if(engineFire[0]) --engineFire[0];
    if(engineFire[1]) --engineFire[1];
    if(bridgeLife) --bridgeLife;
    if(Keyboard_IsKeyPressed(KEY_R)) reset();
    if(stage==STAGE_LOST && lossAge<LOSS_END) {
        ++lossAge;
        /* Follow the drifting craft until the breakup, then hold on the debris. */
        if(lossAge<=LOSS_BURST) driftPlayer();
        if(lossAge<LOSS_BURST)
            playerBank=approachSpeed(playerBank,playerBank<0?-90:90,8);
    }
    if(stage>=STAGE_CLEAR) {
        if(impactLife) --impactLife;
        if(flash) --flash;
        return;
    }
    {
        i8 h=(Keyboard_IsKeyPressed(KEY_RIGHT)?2:0)-(Keyboard_IsKeyPressed(KEY_LEFT)?2:0);
        i8 v=(Keyboard_IsKeyPressed(KEY_UP)?2:0)-(Keyboard_IsKeyPressed(KEY_DOWN)?2:0);
        if(Keyboard_IsKeyPressed(KEY_Q)) {
            Vec eye;
            if(pursuit==FIGHTER_COUNT || !fighters[pursuit].armor)
                for(pursuit=0;pursuit<FIGHTER_COUNT && !fighters[pursuit].armor;++pursuit) {}
            if(pursuit<FIGHTER_COUNT) {
                transform(&fighters[pursuit].pos,&eye);
                if(!h) {
                    if(eye.z<0) h=eye.x<0?-4:4;
                    else h=eye.x<-14?-2:eye.x>14?2:0;
                }
                if(!v && eye.z>0) v=eye.y<-10?-2:eye.y>10?2:0;
            }
        } else pursuit=FIGHTER_COUNT;
        yawRate=ease(yawRate,h);
        pitchRate=ease(pitchRate,v);
    }
    yaw+=yawRate;
    pitch=limit(pitch+pitchRate,-60,60);
    sy=sinAngle(yaw); cy=sinAngle(yaw+64);
    sp=sinAngle(pitch); cp=sinAngle(pitch+64);
    cacheCameraAngles();
    flyPlayer();
    updateInterceptors();
    priorStage=stage;
    updateStage();
    if(stage==STAGE_LOST) {
        lossAge=1;
        lossOrigin=priorStage;
        flash=gunCharge=0;
        rounds[0].life=rounds[1].life=0;
        enemyShots[0].life=enemyShots[1].life=0;
        return;
    }
    if(mission>1) {
        if(missionComplete) {
            if(!impactLife) nextMission();
        } else missionBank(MISSION_UPDATE,0);
    } else if(stage==ASSAULT) {
        updateShipGun();
        if(partsDestroyed==PART_COUNT) finishAssault();
    }
    if(flash) --flash;
    if(cooldown) --cooldown;
    if(!cooldown && (mission>1?!missionComplete:partsDestroyed<PART_COUNT) && Keyboard_IsKeyPressed(KEY_SPACE)) fireRound();
    advanceRounds();
}

static bool placeEffect(u8 slot,Vec view,u8 pattern)
{
    i16 x,y;
    u16 scale;
    u8* entry=&effectSat[slot*4];
    if(view.z<NEAR) return false;
    normalizeProjection(&view);
    scale=projectionScale((u8)view.z);
    x=CX+projectedOffset(view.x,scale);
    if(x<4 || x>251) return false;
    y=CY-projectedOffset(view.y,scale);
    if(y<5 || y>BOTTOM-4) return false;
    entry[0]=y-5;
    entry[1]=x-4;
    entry[2]=pattern;
    return true;
}

static void initEffects(void)
{
    u8 i,pageIndex;
    u8 colors[EFFECT_SLOTS*16];
    /* These SCREEN 5 tables all share the same upper address bits. */
    VDP_RegWriteBakMask(1,(u8)~(R01_ST|R01_MAG),0);
    VDP_RegWrite(6,(u8)(INTERCEPTOR_PATTERNS>>11));
    VDP_RegWrite(11,(u8)(INTERCEPTOR_PATTERNS>>15));
    VDP_WriteVRAM(flightVisuals.patterns,(u16)INTERCEPTOR_PATTERNS,
                  INTERCEPTOR_PATTERNS>>16,sizeof(flightVisuals.patterns));
    Mem_Set(0,effectSat,sizeof(effectSat));
    for(i=0;i<EFFECT_SLOTS;++i) effectSat[i*4]=EFFECT_HIDE_Y;
    effectSat[EFFECT_SLOTS*4]=EFFECT_END_Y;
    Mem_Set(13,colors,sizeof(colors));
    for(i=0;i<FIGHTER_COUNT;++i) {
        u8 slot=i*FIGHTER_EFFECTS;
        Mem_Set(9,colors+slot*16,16);
        Mem_Set(2,colors+(slot+3)*16,16);
    }
    for(i=BOLT_SLOT;i<=IMPACT_SLOT;++i) {
        Mem_Set(2,colors+i*16,16);
        colors[i*16+3]=15;
    }
    Mem_Set(2,colors+DAMAGE_SLOT*16,PART_COUNT*16);
    Mem_Set(9,colors+RADAR_SLOT*16,FIGHTER_COUNT*16);
    Mem_Set(15,colors+(EFFECT_SLOTS-1)*16,16);
    for(pageIndex=0;pageIndex<2;++pageIndex) {
        VDP_WriteVRAM(colors,effectSatLow[pageIndex]-0x200,1,sizeof(colors));
        VDP_WriteVRAM(effectSat,effectSatLow[pageIndex],1,sizeof(effectSat));
    }
    spritesEnabled=false;
}

u8 prepareAircraftDisplay(FighterView* views,u8* order,bool* fighterLock);

static bool gunVisible(u8 gun)
{
    if(!gunArmor[gun]) return false;
    if(gun==GUN_BOW) return ship.z<-120;
    return gun==GUN_PORT?ship.x<-85:ship.x>85;
}

static void prepareEffects(const FighterView* views)
{
    Vec view;
    u8 i;
    fighterLights=boltsDrawn=rearThreat=0;
    for(i=0;i<FIGHTER_COUNT;++i) {
        const Fighter* fighter=&fighters[i];
        u8 slot=i*FIGHTER_EFFECTS;
        const Vec* center=&views[i].view;
        if(playerShield && fighter->armor && fighter->threatening &&
           (!views[i].visible || center->z<34 ||
            center->x>center->z || center->x<-center->z ||
            center->y>(center->z>>1) || center->y<-(center->z>>1))) {
            if(center->x<-24) rearThreat|=1;
            else if(center->x>24) rearThreat|=4;
            else rearThreat|=2;
            if(fighterCounterCharge[i] && (frames&4)) rearThreat|=8;
        }
        if(fighter->armor && fighter->threatening && (frames&2) &&
           views[i].visible && !views[i].behind &&
           ((headingTo(ship.x-fighter->pos.x,ship.z-fighter->pos.z)-fighter->heading+2)&7)<=4) {
            Vec flash=fighter->pos;
            const Vec* nose=&flightVisuals.lightOffset[fighter->heading][0];
            flash.x+=nose->x+nose->x/2;
            flash.z+=nose->z+nose->z/2;
            transform(&flash,&view);
            fighterLights+=placeEffect(slot+3,view,1);
        } else if(!fighter->armor && fighter->burstLife && fighter->burstLife<=FIGHTER_BREAKUP) {
            u8 age=FIGHTER_BREAKUP-fighter->burstLife;
            Vec fragment=fighter->pos;
            transform(&fighter->pos,&view);
            if(age<10 && placeEffect(slot+3,view,age<6?6:5)) effectsVisible=true;
            fragment.x-=6+(i16)age*4;
            fragment.y+=age*2;
            transform(&fragment,&view);
            if(placeEffect(slot,view,age<12?7:2)) effectsVisible=true;
            fragment.x+=12+age*7;
            fragment.y-=age*4;
            fragment.z+=age*3;
            transform(&fragment,&view);
            if(placeEffect(slot+1,view,age<12?7:2)) effectsVisible=true;
            fragment.x=fighter->pos.x;
            fragment.y=fighter->pos.y+7+age*3;
            transform(&fragment,&view);
            if(placeEffect(slot+2,view,age<5?6:7)) effectsVisible=true;
        }
    }
    for(i=0;i<ENEMY_SHOTS;++i) if(enemyShots[i].life) {
        const Vec* pos=&enemyShots[i].pos;
        Vec world={pos->x>>4,pos->y>>4,pos->z>>4};
        transform(&world,&view);
        boltsDrawn+=placeEffect(BOLT_SLOT+i,view,view.z<160?4:3);
    }
    if(impactLife) {
        transform(&impactPosition,&view);
        if(placeEffect(IMPACT_SLOT,view,impactLife>5?5:2)) effectsVisible=true;
    }
    for(i=0;i<PLAYER_ROUNDS;++i) if(rounds[i].life) {
        transform(&rounds[i].pos,&view);
        if(placeEffect(ROUND_SLOT+i,view,view.z<180?4:3)) effectsVisible=true;
    }
    if(stage==ASSAULT && partsDestroyed<PART_COUNT)
        for(i=0;i<GUN_COUNT;++i) if(gunVisible(i)) {
            transform(&shipGun[i],&view);
            if(placeEffect(GUN_SLOT+i,view,i==gunSide && gunCharge?5:2))
                effectsVisible=true;
        }
    if(stage==ASSAULT) for(i=0;i<PART_COUNT;++i) {
        u8 hp=armor[i],phase=(frames+i*5)&15;
        if(hp && hp<partCapacity[i] &&
           phase<(hp==1?10:hp<=partCapacity[i]/2?6:3)) {
            Vec spark=flightVisuals.partMarkers[i];
            if(i==PART_PORT_FIN || i==PART_STARBOARD_FIN)
                spark.x=i==PART_PORT_FIN?-88:88;
            spark.x+=i&1?phase*2:-phase*2;
            spark.y+=phase;
            spark.z+=phase*2;
            transform(&spark,&view);
            if(placeEffect(DAMAGE_SLOT+i,view,phase<2?5:phase<7?2:0))
                effectsVisible=true;
        }
    }
}

static void presentEffects(void)
{
    if(fighterLights || boltsDrawn || effectsVisible) {
        VDP_WriteVRAM(effectSat,effectSatLow[page],1,sizeof(effectSat));
        VDP_RegWrite(5,(u8)(effectSatLow[page]>>7)|7);
        if(!spritesEnabled) VDP_EnableSprite(TRUE);
        spritesEnabled=true;
    } else if(spritesEnabled) {
        VDP_DisableSprite();
        spritesEnabled=false;
    }
}

static void drawFighters(const FighterView* views,const u8* order,u8 count,bool behind)
{
    u8 n;
    bool drawn=false;
    for(n=0;n<count;++n) {
        u8 i=order[n];
        if(views[i].behind==behind) {
            u8 roll=0,biosSlot=Sys_GetPageSlot(0);
            if(!fighters[i].armor) {
                roll=12+(FIGHTER_WRECK_TIME-fighters[i].burstLife)*6;
                if(i&1) roll=-roll;
            }
            Sys_SetPage0Slot(g_ROMSlotID);
            setInterceptorMatrix(viewMatrix,&views[i].view,fighters[i].heading,
                                 fighterPitch[i],fighterBank[i],roll);
            Sys_SetPage0Slot(biosSlot);
            EnableInterrupt();
            if(!Geo3D_DrawInterceptor(INTERCEPTOR_VERTICES,INTERCEPTOR_FACES)) {
                geoFault=true;
                break;
            }
            ++fighterDrawn;
            drawn=true;
        }
    }
    if(drawn) Geo3D_SetMatrix(viewMatrix,&viewTranslation);
}

static const u8 markerColors[]={5,11,9};

static void drawDiamondLines(u16 x,u16 y,u8 r,u8 color)
{
    /* Equal slopes share length, color and command across all edges. */
    g_VDP_Command.NX=r;
    g_VDP_Command.NY=r;
    g_VDP_Command.CLR=color;
    g_VDP_Command.CMD=VDP_CMD_LINE;
    g_VDP_Command.DX=x-r;
    g_VDP_Command.DY=y;
    g_VDP_Command.ARG=VDP_ARG_DIY_UP;
    VDP_CommandSetupR36();
    g_VDP_Command.DX=x;
    g_VDP_Command.DY=y-r;
    g_VDP_Command.ARG=0;
    VDP_CommandSetupR36();
    g_VDP_Command.DX=x+r;
    g_VDP_Command.DY=y;
    g_VDP_Command.ARG=VDP_ARG_DIX_LEFT;
    VDP_CommandSetupR36();
    g_VDP_Command.DX=x;
    g_VDP_Command.DY=y+r;
    g_VDP_Command.ARG=VDP_ARG_DIX_LEFT|VDP_ARG_DIY_UP;
    VDP_CommandSetupR36();
}

static void drawTurretMarker(Point s,i16 r,u8 state,u16 base)
{
    u8 color=markerColors[state];
    if(s.x>=r && s.x<=255-r && s.y>=r && s.y<=BOTTOM-r) {
        drawDiamondLines(s.x,base+s.y,r,color);
    } else {
        screenLine(s.x-r,s.y,s.x,s.y-r,color);
        screenLine(s.x,s.y-r,s.x+r,s.y,color);
        screenLine(s.x+r,s.y,s.x,s.y+r,color);
        screenLine(s.x,s.y+r,s.x-r,s.y,color);
    }
}

static void drawStarsOnBlack(void)
{
    u8 i;
    u16 pageAddress=(u16)page<<15;
    i16 dx=ship.x-skyOrigin.x,dy=ship.y-skyOrigin.y,dz=ship.z-skyOrigin.z;
    u8 turnX=yaw*3,turnY=pitch*2;
    /* Advance the foreground layer only by actual camera travel. */
    skyTravel+=(signedProduct(dx,mul8(sy,cp))+signedProduct(dy,sp)+
                signedProduct(dz,mul8(cy,cp)))>>8;
    skySide+=(signedProduct(dx,cy)-signedProduct(dz,sy))>>8;
    skyLift+=dy;
    skyOrigin=ship;
    for(i=0;i<sizeof(stars)/sizeof(stars[0]);++i) {
        const Star* star=&stars[i];
        u8 x,y,ink;
        if(star->phase) {
            u8 z=star->phase-skyTravel;
            u16 scale;
            i16 sx,sy;
            if(z<42) continue;
            scale=projectionScale(z);
            sx=CX+projectedOffset((i8)(star->x-skySide),scale);
            sy=CY-projectedOffset((i8)(star->y-skyLift),scale);
            if(sx<0 || sx>255 || sy<0 || sy>BOTTOM) continue;
            x=sx; y=sy;
            ink=z<92?0x11:(x&1?12:0xc0);
        } else {
            x=star->x-turnX;
            y=star->y+turnY;
            if(y>BOTTOM) continue;
            ink=x&1?5:0x50;
        }
        VDP_Poke(ink,pageAddress+((u16)y<<7)+(x>>1),0);
    }
}

static u8 turretRadius(u16 depth)
{
    if(depth<70) return 23;
    if(depth>400) return 3;
    return 1600u/depth;
}

static void blastBlock(Point s,i16 w,i16 h,u8 ink,u16 base)
{
    i16 left=limit(s.x-w,0,256)&~1,right=limit(s.x+w,0,256)&~1;
    i16 top=limit(s.y-h,0,BOTTOM+1),bottom=limit(s.y+h,0,BOTTOM+1);
    if(right>left && bottom>top)
        VDP_CommandHMMV(left,base+top,right-left,bottom-top,ink);
}

static void drawEngineDebris(Point center,i16 radius,u8 age,u16 base)
{
    i16 spread=radius+age*3;
    i16 size=limit(radius>>3,2,6);
    Point shard={center.x-spread,center.y-(spread>>1)};
    blastBlock(shard,size,2,0xee,base);
    --shard.y;
    blastBlock(shard,size>>1,2,0x77,base);
    shard.x=center.x+spread;
    shard.y=center.y-(spread>>2);
    blastBlock(shard,size,2,0xcc,base);
    ++shard.y;
    blastBlock(shard,2,size>>1,0x88,base);
    shard.x=center.x+(spread>>1);
    shard.y=center.y+(spread>>1);
    blastBlock(shard,size,2,0x66,base);
}

static void drawFinalBlast(u16 base)
{
    u8 i;
    for(i=0;i<7;++i) {
        Vec center;
        i8 age;
        if(i<5) {
            if(!wreckBlast || (wreckBlast>BLAST_BREAKUP && wreckBlast<=BLAST_BREAKUP+2))
                continue;
            center=flightVisuals.blastCenters[i];
            age=BLAST_FRAMES-wreckBlast-flightVisuals.blastDelay[i];
        } else {
            u8 fire=engineFire[i-5];
            if(!fire) continue;
            age=ENGINE_FIRE_FRAMES-fire;
            center=flightVisuals.partMarkers[i-5];
            center.z+=age*5;
            if(ship.z<=center.z) continue;
        }
        if(age>=0 && age<(i<2?6:15)) {
            Vec eye=camera(center);
            if(eye.z>=NEAR) {
                Point s=project(eye);
                i16 spread=i>=5?age<5?4+age*2:16-age:i<2?age+2:age<9?age+12:30-age;
                i16 r=limit((turretRadius(eye.z)+3)*spread/2,4,i>=5?48:i<2?15:98);
                u8 ink=i>=5 && age>=8?0x88:age<10?0x99:age<12?0x55:0x88;
                blastBlock(s,r,r>>2,ink,base);
                blastBlock(s,r-(r>>3),r>>1,ink,base);
                blastBlock(s,(r*5)>>3,(r*3)>>2,ink,base);
                if(age<8) {
                    blastBlock(s,(r*3)>>2,(r*3)>>3,0x22,base);
                    blastBlock(s,r>>1,r>>1,age<5?0xff:0x22,base);
                }
                if(i>=5 && age>=2) drawEngineDebris(s,r,age,base);
            }
        }
    }
}

static void drawStageLabel(u16 base)
{
    /* Five 3x5 glyphs for FIGHT, ROCKS, HULL, CLEAR and LOST. */
    u8 col,row,bit;
    VDP_CommandHMMV(172,base+202,24,5,0);
    for(col=0;col<5;++col) {
        u16 glyph=flightVisuals.stageGlyphs[stage][col];
        if(col==4 && stage==ASSAULT && mission>1) glyph=mission==2?0x73e7:0x73cf;
        for(row=0;row<5;++row) for(bit=0;bit<3;++bit) {
            if(glyph&0x4000) VDP_DrawPoint(172+4*col+bit,base+202+row,
                                          stage==STAGE_LOST?9:10,0);
            glyph<<=1;
        }
    }
}

static void drawPlayer(void)
{
    u8 pitchAngle=18+pitch/2+nosePitch;
    i16 ps=sinAngle(pitchAngle),pc=sinAngle(pitchAngle+64);
    i16 rs=sinAngle((u8)playerBank),rc=sinAngle((u8)(playerBank+64));
    i16 centerY=164-((playerBank<0?-playerBank:playerBank)>>3)+(lossAge>>1);
    i16 matrix[9];
    Vec offset={playerBank<0?-(i16)lossAge*3:(i16)lossAge*3,0,395};
    matrix[0]=rc*64;
    matrix[1]=-(signedProduct(rs,pc)>>2);
    matrix[2]=(signedProduct(rs,ps)>>2)+playerBank*32;
    matrix[3]=rs*64;
    matrix[4]=signedProduct(rc,pc)>>2;
    matrix[5]=-(signedProduct(rc,ps)>>2);
    matrix[6]=0;
    matrix[7]=-ps*64;
    matrix[8]=-pc*64;
    if(flash) VDP_DrawPoint(CX,((u16)page<<8)+centerY-10,15,0);
    VDP_CommandWait();
    Geo3D_SetMatrix(matrix,&offset);
    if(!Geo3D_DrawPlayer(PLAYER_VERTEX_COUNT,lossAge>=LOSS_DARK?PLAYER_DARK_FACE_COUNT:PLAYER_FACE_COUNT,centerY,CY))
        geoFault=true;
}

static void drawPlayerBlast(u16 base)
{
    static const i8 dx[]={-5,4,-3,3,-1,1};
    static const i8 dy[]={-1,-2,2,2,-4,3};
    u8 i,age=lossAge-LOSS_BURST;
    Point center={CX+(playerBank<0?-11:11),160};
    if(age<8) {
        i16 radius=13+age*4;
        blastBlock(center,radius,radius>>1,0x99,base);
        blastBlock(center,(radius*3)>>2,(radius*3)>>2,0x22,base);
        if(age<5) blastBlock(center,radius>>1,radius>>2,0xff,base);
    }
    for(i=0;i<6;++i) {
        Point shard={center.x+dx[i]*(age+1),center.y+dy[i]*(age+1)};
        blastBlock(shard,i&1?3:2,1,age<8?0x22:i&1?0x11:0x55,base);
    }
}

static void pointGun(void)
{
    u8 heading=yaw+(-playerBank/8);
    u8 elevation;
    i16 flat;
    nosePitch=pitch/8+shipDrift.y/32;
    elevation=pitch+nosePitch;
    flat=sinAngle(elevation+64);
    gunStep.x=mul8(sinAngle(heading),flat)*3/8;
    gunStep.y=sinAngle(elevation)*3/8;
    gunStep.z=mul8(sinAngle(heading+64),flat)*3/8;
}

static void render(void)
{
    FighterView views[FIGHTER_COUNT];
    u8 order[FIGHTER_COUNT],count=0;
    bool fighterLock=false;
    u8 i,aim;
    u16 base=(u16)page<<8;
    fighterVisible=fighterDrawn=0;
    /* Compute visibility, targeting and sprites while the VDP clears. */
    VDP_CommandHMMV(0,base,256,BOTTOM+1,0);
    calculateResidentView();
    pointGun();
    {
        u8 biosSlot=Sys_GetPageSlot(0);
        Sys_SetPage0Slot(g_ROMSlotID);
        count=prepareAircraftDisplay(views,order,&fighterLock);
        if(leadFighter<FIGHTER_COUNT) {
            aimInterceptorRound(&gunStep,&ship,leadFighter,leadFlight);
        }
        Sys_SetPage0Slot(biosSlot);
        EnableInterrupt();
    }
    gunAim=project((Vec){cameraDot(&gunStep,viewMatrix),
                         cameraDot(&gunStep,viewMatrix+3),
                         cameraDot(&gunStep,viewMatrix+6)});
    aim=(fighterLock || (stage==BELT && rockInSight()))?10:15;
    if(stage==ASSAULT && aim!=10) {
        if(mission==1) {
            if(targetShip(&ship,&gunStep,3800,0,ship.z>=ENGINE_ATTACK_Z)>=0) aim=10;
        } else {
            EnemyShot probe={ship,gunStep,0};
            if(missionBank(MISSION_AIM,&probe)) aim=10;
        }
    }
    prepareEffects(views);
    VDP_CommandWait();
    drawStarsOnBlack();
    Geo3D_BeginHullFrame(base);
    Geo3D_SetMatrix(viewMatrix,&viewTranslation);
    drawFighters(views,order,count,true);
    if(fighterDrawn) {
        Geo3D_BeginHullFrame(base);
        Geo3D_SetTranslation(&viewTranslation);
    }
    if(mission==1) {
        if(stage!=STAGE_CLEAR || finLife[0] || finLife[1]) drawResidentHull();
        if(wreckBlast || engineFire[0] || engineFire[1]) drawFinalBlast(base);
        if(stage==BELT || (stage==STAGE_LOST && lossOrigin==BELT)) missionBank(MISSION_DRAW,0);
    } else missionBank(MISSION_DRAW,0);
    drawFighters(views,order,count,false);
    if(geoFault) return;
    ++directFrames;
    if(mission==1 && stage==ASSAULT) for(i=0;i<PART_COUNT+GUN_COUNT;++i) {
        Vec p;
        u8 state;
        if(i<PART_COUNT) {
            if(!armor[i] || (i<PART_PORT_FIN && ship.z<ENGINE_ATTACK_Z)) continue;
            transform(&flightVisuals.partMarkers[i],&p);
            state=armor[i]==partCapacity[i]?2:1;
        } else {
            u8 gun=i-PART_COUNT;
            if(!gunVisible(gun)) continue;
            transform(&shipGun[gun],&p);
            state=gunCharge && gunSide==gun?2:0;
        }
        if(p.z>NEAR) {
            Point s=project(p);
            if(!outcode(s))
                drawTurretMarker(s,i<PART_COUNT?turretRadius(p.z):7,state,base);
        }
    }
    if(lossAge<LOSS_BURST) drawPlayer();
    else if(lossAge<LOSS_END) drawPlayerBlast(base);
    if(lossAge==1) blastBlock((Point){CX+7,170},8,4,0xff,base);
    if(geoFault) return;
    if(!lossAge && gunAim.x>=13 && gunAim.x<=242 && gunAim.y>=10 && gunAim.y<=BOTTOM-10) {
        VDP_DrawLine(gunAim.x-13,gunAim.y+base,8,0,aim,0,0);
        VDP_DrawLine(gunAim.x+5,gunAim.y+base,8,0,aim,0,0);
        VDP_DrawLine(gunAim.x,gunAim.y-10+base,6,0,aim,1,0);
        VDP_DrawLine(gunAim.x,gunAim.y+4+base,6,0,aim,1,0);
    }
    for(i=0;i<PART_COUNT;++i) {
        u8 hp=stage==ASSAULT?armor[i]:255;
        u8 left=106+i*12;
        if(hp==hudParts[page][i]) continue;
        VDP_CommandLMMV(left,base+202,partCapacity[i],5,hp==255?0:8,0);
        if(hp && hp!=255)
            VDP_CommandLMMV(left,base+202,hp,5,9,0);
        hudParts[page][i]=hp;
    }
    if(throttle!=hudThrottle[page]) {
        VDP_CommandLMMV(209,base+202,38,5,5,0);
        if(throttle>=0) VDP_CommandLMMV(224,base+202,1+throttle,5,7,0);
        else VDP_CommandLMMV(224+throttle,base+202,1-throttle,5,11,0);
        hudThrottle[page]=throttle;
    }
    if(playerShield!=hudShield[page]) {
        for(i=0;i<SHIELD_MAX;++i)
            VDP_CommandLMMV(47+i*8,base+202,5,5,i<playerShield?13:8,0);
        hudShield[page]=playerShield;
    }
    if(rearThreat!=hudThreat[page]) {
        for(i=0;i<3;++i)
            VDP_CommandLMMV(76+i*8,base+202,5,5,rearThreat&(1<<i)?(rearThreat&8?9:2):0,0);
        hudThreat[page]=rearThreat;
    }
    if(stage!=hudStage[page] && (!lossAge || lossAge>=LOSS_END)) {
        drawStageLabel(base);
        hudStage[page]=stage;
    }
    VDP_CommandWait();
    presentEffects();
    {
        bool glow=wreckBlast>BLAST_BREAKUP && wreckBlast<=BLAST_BREAKUP+2;
        if(glow!=wreckGlow) {
            VDP_SetPaletteEntry(3,glow?RGB16(4,6,7):RGB16(1,2,4));
            VDP_SetPaletteEntry(4,glow?RGB16(7,7,7):RGB16(3,5,7));
            VDP_SetPaletteEntry(6,glow?RGB16(4,6,7):RGB16(1,2,6));
            VDP_SetPaletteEntry(7,glow?RGB16(5,7,7):RGB16(2,4,6));
            VDP_SetPaletteEntry(8,glow?RGB16(3,5,7):RGB16(0,1,3));
            VDP_SetPaletteEntry(12,glow?RGB16(6,7,7):RGB16(2,4,6));
            VDP_SetPaletteEntry(14,glow?RGB16(7,7,7):RGB16(3,5,7));
            wreckGlow=glow;
        }
    }
    VDP_SetPage(page);
    page^=1;
    ++frames;
}

static void initPages(void)
{
    for(page=0;page<2;++page) {
        u16 base=(u16)page<<8;
        Mem_Set(254,hudParts[page],PART_COUNT);
        hudThrottle[page]=127;
        hudShield[page]=255;
        hudThreat[page]=255;
        hudStage[page]=255;
        VDP_CommandLMMV(0,base+197,256,1,5,0);
        VDP_CommandLMMV(9,base+202,5,5,speedVideo?10:5,0);
        VDP_CommandLMMV(18,base+202,5,5,cpuMode==2?10:5,0);
        VDP_CommandLMMV(27,base+202,5,5,geo3dActive?10:5,0);
    }
}

#define FLIGHT_FRAME_TICKS 3
static const volatile u8* const flightClock=(const volatile u8*)0xfc9e;
static u8 flightFrameStart;

static void waitFlightFrame(void)
{
    /* Keep the three-VBlank cadence. If drawing already took three
       ticks, start the next update without waiting for a fourth tick. */
    while((u8)(*flightClock-flightFrameStart)<FLIGHT_FRAME_TICKS) Halt();
    flightFrameStart=*flightClock;
}

static void requireHardware(void)
{
    const char* text="CitadelRun requires R800, V9968 and Geo3D v2.";
    VDP_SetMode(VDP_MODE_SCREEN0);
    while(*text) BIOS_TextPrintChar(*text++);
    for(;;) Halt();
}

void main(void)
{
    reset();
    frames=0; cpuMode=0;
    /* turbo R BIOS CHGCPU and GETCPU live at 0180h and 0183h. */
    if(BIOS_GetMSXVersion()==MSXVER_TR) {
        ((void(*)(u8))0x0180)(0x82);
        cpuMode=((u8(*)(void))0x0183)();
    }
    if(cpuMode!=2) requireHardware();
    VDP_SetMode(VDP_MODE_SCREEN5);
    VDP_DisableSprite();
    VDP_SetBackdropColor(0);
    v9968Control=0;
    VDP_RegWrite(21,0x3a);
    speedVideo=((VDP_ReadStatus(1)>>1)&31)==3;
    VDP_RegWrite(15,0);
    if(!speedVideo) requireHardware();
    VDP_RegWrite(20,0x01);
    VDP_SetPaletteEntry(0,0);
    geo3dActive=Geo3D_Detect();
    if(!geo3dActive || !Geo3D_HasMeshRanges()) requireHardware();
    residentFrames=0;
    directFrames=nearClippedFaces=geoFault=0;
    Geo3D_SetIdentity();
    Geo3D_SetView(124,CX,CY,NEAR,256,BOTTOM+1);
    {
        static const u16 colors[]={0,RGB16(5,5,6),RGB16(7,5,0),RGB16(1,2,4),RGB16(3,5,7),RGB16(2,3,4),RGB16(1,2,6),RGB16(2,4,6),RGB16(0,1,3),RGB16(7,2,3),RGB16(3,7,7),RGB16(4,6,7),RGB16(2,4,6),RGB16(2,7,7),RGB16(3,5,7)};
        u8 i;
        for(i=1;i<15;++i) VDP_SetPaletteEntry(i,colors[i]);
    }
    {
        loadRomAssets();
    }
    /* Clear both bitmap pages once. Subsequent clears cover the old line bounds. */
    VDP_FillVRAM(0,0,0,32768u);
    VDP_FillVRAM(0,32768u,0,32768u);
    initEffects();
    initPages();
    page=1;
    flightFrameStart=*flightClock-FLIGHT_FRAME_TICKS;
    for(;;) {
        waitFlightFrame();
        if(geoFault) requireHardware();
        update();
        render();
    }
}

























