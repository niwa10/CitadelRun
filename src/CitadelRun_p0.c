#include "geo3d.h"
#include "assault_parts.h"

typedef GeoVertex Vec;
typedef GeoFace Face;

#define CITADEL_ASSET_DATA
#include "battleship.h"
#include "player_mesh.h"
#include "world_models.h"
#include "flight_assets.h"
#include "hull_damage.h"

extern Vec hull[HULL_VERTEX_COUNT];
extern Face faces[FACE_COUNT];
extern HullTrim hullTrim[HULL_TRIM_COUNT];
static u8 scorchFace[SCORCH_COUNT],scorchNext[SCORCH_REGIONS];
static u8 scorchU[SCORCH_COUNT],scorchV[SCORCH_COUNT];

static void buildFace(u8 index)
{
    const Face* face=&faces[index];
    Vec v[4],sum={0,0,0};
    i16 ux,uy,uz,vx,vy,vz;
    Vec* n=&faceNormal[index];
    u8 j;
    for(j=0;j<4;++j) {
        v[j]=hull[face->v[j]];
        sum.x+=v[j].x; sum.y+=v[j].y; sum.z+=v[j].z;
    }
    faceCenter[index]=(Vec){sum.x/4,sum.y/4,sum.z/4};
    ux=v[1].x-v[0].x; uy=v[1].y-v[0].y; uz=v[1].z-v[0].z;
    vx=v[2].x-v[0].x; vy=v[2].y-v[0].y; vz=v[2].z-v[0].z;
    n->x=(signedProduct(uy,vz)-signedProduct(uz,vy))/2;
    n->y=(signedProduct(uz,vx)-signedProduct(ux,vz))/2;
    n->z=(signedProduct(ux,vy)-signedProduct(uy,vx))/2;
    facePlane[index]=signedDot(&v[0],&n->x);
    Geo3D_ReplaceHullQuad(v,index+1,face->color);
}

void rebuildHull(void)
{
    u8 i;
    Mem_Copy(romHull,hull,sizeof(hull));
    Mem_Set(0,scorchMask,FACE_COUNT);
    Mem_Set(255,scorchFace,SCORCH_COUNT);
    Mem_Set(0,scorchNext,SCORCH_REGIONS);
    Geo3D_BeginResidentHull();
    for(i=0;i<FACE_COUNT;++i) buildFace(i);
    for(i=0;i<HULL_TRIM_COUNT;++i)
        Geo3D_StoreHullQuad(hullTrim[i].vertex,FACE_COUNT+i+1,hullTrim[i].color);
}

static i16 blend(i16 a,i16 b,u8 weight)
{
    return a+((i16)signedProduct(b-a,weight)>>4);
}

static Vec surfacePoint(const Face* f,u8 u,u8 v)
{
    const Vec* a=&hull[f->v[0]];
    const Vec* b=&hull[f->v[1]];
    const Vec* c=&hull[f->v[2]];
    const Vec* d=&hull[f->v[3]];
    Vec point={blend(blend(a->x,b->x,u),blend(d->x,c->x,u),v),
               blend(blend(a->y,b->y,u),blend(d->y,c->y,u),v),
               blend(blend(a->z,b->z,u),blend(d->z,c->z,u),v)};
    return point;
}

static i16 absDist(i16 value)
{
    return value<0?-value:value;
}

static void placeScorch(u8 slot)
{
    const Face* face=&faces[scorchFace[slot]];
    u8 u=scorchU[slot],v=scorchV[slot];
    scorches[slot][0]=surfacePoint(face,u-2,v);
    scorches[slot][1]=surfacePoint(face,u,v-2);
    scorches[slot][2]=surfacePoint(face,u+2,v+1);
    scorches[slot][3]=surfacePoint(face,u,v+2);
    Geo3D_StoreScorch(scorches[slot],slot);
}

static void chipPart(u8 part,u8 severity)
{
    u8 index;
    hull[chipVertices[part][0]]=chippedVertices[severity][part][0];
    hull[chipVertices[part][1]]=chippedVertices[severity][part][1];
    for(index=chipFaceStart[part];index<chipFaceStart[part+1];++index) {
        Vec pivot=faceCenter[index];
        buildFace(index);
        /* Keep the intact hull's pivot for the detached-fin animation. */
        faceCenter[index]=pivot;
    }
    for(index=part*2;index<part*2+2;++index)
        if(scorchFace[index]!=255) placeScorch(index);
}

void scarHull(u8 part,const Vec* origin,const Vec* step,i16 depth,u8 armor)
{
    Vec hit={origin->x+(signedProduct(step->x,depth)>>8),
             origin->y+(signedProduct(step->y,depth)>>8),
             origin->z+(signedProduct(step->z,depth)>>8)};
    u8 angleU=8,angleV=8,index,bestFace=255;
    u8 chipThreshold=part<PART_PORT_FIN?3:2;
    bool chipped=part<PART_BRIDGE && armor<=chipThreshold;
    u8 severity=armor==1;
    u8 start=part<PART_BRIDGE?chipFaceStart[part]:0;
    u8 end=part<PART_BRIDGE?chipFaceStart[part+1]:FACE_COUNT;
    i16 best=32767;
    if(chipped && (armor==1 || armor==chipThreshold))
        chipPart(part,severity);
    for(index=start;index<end;++index) if(facePart[index]==part) {
        u8 u,v;
        if(part!=PART_PORT_FIN && part!=PART_STARBOARD_FIN &&
           signedDot(step,&faceNormal[index].x)>=0) continue;
        /* Place the decal on the closest sample of the impacted plate. */
        for(u=4;u<=12;u+=4) for(v=4;v<=12;v+=4) {
            Vec point=surfacePoint(&faces[index],u,v);
            i16 distance;
            distance=absDist(point.x-hit.x)+absDist(point.y-hit.y)+absDist(point.z-hit.z);
            if(distance<best) {best=distance; bestFace=index; angleU=u; angleV=v;}
        }
    }
    if(bestFace!=255) {
        u8 region=part==PART_HULL?PART_COUNT:part;
        u8 lane=scorchNext[region],slot=region*2+lane,flag=1<<lane;
        for(index=region*2;index<region*2+2;++index)
            if(scorchFace[index]==bestFace && scorchU[index]==angleU && scorchV[index]==angleV)
                return;
        if(scorchFace[slot]!=255) scorchMask[scorchFace[slot]]&=~flag;
        scorchFace[slot]=bestFace;
        scorchMask[bestFace]|=flag;
        scorchU[slot]=angleU;
        scorchV[slot]=angleV;
        placeScorch(slot);
        scorchNext[region]=lane^1;
    }
}

typedef struct { Vec low,high; } HitBox;
static const HitBox partBox[PART_COUNT]={
    {{-74,-38,142},{-23,17,199}}, {{23,-38,142},{74,17,199}},
    {{-152,-1,97},{-98,13,183}}, {{98,-1,97},{152,13,183}},
    {{-43,36,31},{43,82,143}}
};
static const HitBox hullBox={{-96,-24,-202},{96,34,173}};
static const HitBox gunBox[]={
    {{2,37,-132},{26,55,-108}},
    {{-124,10,14},{-103,30,38}},{{103,10,14},{124,30,38}}
};
extern u8 armor[PART_COUNT],gunArmor[GUN_COUNT];
static bool slab(i16 p,i16 dir,i16 lo,i16 hi,i16* enter,i16* exit)
{
    i16 nearDelta,farDelta;
    i32 nearNumerator,farNumerator;
    if(!dir) return p>=lo && p<=hi;
    if(dir>0) {
        nearDelta=lo-p;
        farDelta=hi-p;
    } else {
        nearDelta=p-hi;
        farDelta=p-lo;
        dir=-dir;
    }
    /* The interval starts at zero. Keep the original truncation toward
       zero, including negative fractions that round to zero. */
    if(farDelta<0) {
        if(farDelta<-1 || dir<=256 || *enter!=0) return false;
        *exit=0;
        return true;
    }
    nearNumerator=(i32)nearDelta*256;
    farNumerator=(i32)farDelta*256;
    if(nearNumerator>=signedProduct(*exit+1,dir) ||
       farNumerator<signedProduct(*enter,dir)) return false;
    if(nearNumerator>=signedProduct(*enter+1,dir))
        *enter=nearNumerator<=65535L?(u16)nearNumerator/(u16)dir:nearNumerator/dir;
    if(farNumerator<signedProduct(*exit,dir))
        *exit=farNumerator<=65535L?(u16)farNumerator/(u16)dir:farNumerator/dir;
    return true;
}

static bool rayHits(const HitBox* box,const Vec* origin,const Vec* ray,i16* enter,i16 maximum)
{
    i16 exit=maximum;
    *enter=0;
    return slab(origin->z,ray->z,box->low.z,box->high.z,enter,&exit) &&
           slab(origin->x,ray->x,box->low.x,box->high.x,enter,&exit) &&
           slab(origin->y,ray->y,box->low.y,box->high.y,enter,&exit);
}

bool roundHitsBanked(const Vec* origin,const Vec* step,const Vec* target,i16 width,i16 height)
{
    HitBox box={{target->x-width,target->y-height,target->z-width},
                {target->x+width,target->y+height,target->z+width}};
    i16 enter;
    return rayHits(&box,origin,step,&enter,256);
}

i16 sinAngle(u8 angle);
#include "fighter_wreck.h"

i8 targetShipBanked(const Vec* origin,const Vec* ray,i16 best,i16* contact,bool aftShot)
{
    i16 enter;
    i8 chosen=-1;
    u8 i;
    for(i=0;i<PART_COUNT;++i) {
        if(i<PART_PORT_FIN && !aftShot) continue;
        if(armor[i] && rayHits(&partBox[i],origin,ray,&enter,best-1)) {
            best=enter;
            chosen=i;
            if(!best) goto found;
        }
    }
    for(i=0;i<GUN_COUNT;++i) {
        if(gunArmor[i] && rayHits(&gunBox[i],origin,ray,&enter,best-1)) {
            best=enter;
            chosen=PART_COUNT+i;
            if(!best) goto found;
        }
    }
    if((contact || chosen>=0) && rayHits(&hullBox,origin,ray,&enter,best-1)) {
        if(!contact) return -1;
        chosen=PART_COUNT+GUN_COUNT;
        best=enter;
    }
found:
    if(contact) *contact=best;
    return chosen;
}

void setInterceptorMatrix(const i16* view,const Vec* center,u8 heading,i8 pitch,i8 bank,u8 wreckRoll)
{
    i16 matrix[9];
    u8 angle=heading<<5;
    i16 s=sinAngle(angle),c=sinAngle(angle+64);
    u8 j;
    for(j=0;j<9;j+=3) {
        matrix[j]=(signedProduct(c,view[j])+signedProduct(s,view[j+2]))>>8;
        matrix[j+1]=view[j+1];
        matrix[j+2]=(signedProduct(c,view[j+2])-signedProduct(s,view[j]))>>8;
    }
    if(pitch) {
        s=sinAngle(pitch);
        c=sinAngle(pitch+64);
        for(j=0;j<9;j+=3) {
            i16 y=matrix[j+1],z=matrix[j+2];
            matrix[j+1]=(signedProduct(c,y)+signedProduct(s,z))>>8;
            matrix[j+2]=(signedProduct(c,z)-signedProduct(s,y))>>8;
        }
    }
    if(bank) {
        s=sinAngle(bank);
        c=sinAngle(bank+64);
        for(j=0;j<9;j+=3) {
            i16 x=matrix[j],y=matrix[j+1];
            matrix[j]=(signedProduct(c,x)+signedProduct(s,y))>>8;
            matrix[j+1]=(signedProduct(c,y)-signedProduct(s,x))>>8;
        }
    }
    if(wreckRoll) {
        s=sinAngle(wreckRoll);
        c=sinAngle(wreckRoll+64);
        for(j=0;j<3;++j) {
            i16 x=matrix[j],y=matrix[j+3];
            matrix[j]=(signedProduct(c,x)-signedProduct(s,y))>>8;
            matrix[j+3]=(signedProduct(s,x)+signedProduct(c,y))>>8;
        }
    }
    Geo3D_SetMatrix(matrix,center);
}

#include "assault.h"
#include "interceptor.h"
#include "missions.h"

typedef GeoPoint Point;
extern Vec ship,viewTranslation;
extern i16 viewMatrix[9];
extern u8 yaw,effectSat[];
extern Fighter fighters[FIGHTER_COUNT];
extern FighterVelocity fighterVelocity[FIGHTER_COUNT];
extern u8 leadFighter,leadFlight;
extern u8 fighterCounterCharge[FIGHTER_COUNT];
extern volatile u8 frames;
extern bool effectsVisible;
extern volatile u8 fighterVisible;
u8 headingTo(i16 dx,i16 dz);
i16 cameraDot(const Vec* v,const i16* row);
Point project(Vec p);

bool canHitFighter(const Vec* view);

static void radarBlip(u8 slot,i16 x,i16 z,u8 pattern)
{
    static const i8 axis[]={0,11,16,11,0,-11,-16,-11};
    u16 dx=x<0?-x:x,dz=z<0?-z:z;
    u16 distance=dx>dz?dx+(dz>>1):dz+(dx>>1);
    u8 direction=(4-headingTo(x,z)-((yaw+16)>>5))&7;
    u8 radius=distance>=480?20:5+(distance>>5);
    u8* entry=&effectSat[slot*4];
    entry[0]=27+(signedProduct(radius,axis[(direction+6)&7])>>4);
    entry[1]=220+(signedProduct(radius,axis[direction])>>4);
    entry[2]=pattern;
}

static bool prepareFighterView(const Fighter* fighter,FighterView* info)
{
    Vec view;
    Point center;
    info->visible=info->behind=false;
    info->view.x=info->view.y=0;
    info->view.z=0;
    if(!fighter->armor && fighter->burstLife<=FIGHTER_BREAKUP) return false;
    view.x=cameraDot(&fighter->pos,viewMatrix)+viewTranslation.x;
    view.y=cameraDot(&fighter->pos,viewMatrix+3)+viewTranslation.y;
    view.z=cameraDot(&fighter->pos,viewMatrix+6)+viewTranslation.z;
    info->behind=view.z>viewTranslation.z;
    info->view.x=view.x;
    info->view.y=view.y;
    info->view.z=view.z;
    if(view.z<34) return false;
    /* This central cone is wholly inside the existing projected guard
       bands. Positions near the screen edges still use exact projection. */
    if(view.x>=-view.z && view.x<=view.z &&
       view.y>=-(view.z>>1) && view.y<=(view.z>>1)) {
        info->visible=true;
    } else {
        center=project(view);
        info->visible=center.x>=-64 && center.x<=319 &&
                      center.y>=-26 && center.y<=FLIGHT_VIEW_BOTTOM+26;
    }
    if(info->visible) ++fighterVisible;
    return fighter->armor && canHitFighter(&view);
}

/* Share a living aircraft's unused breakup slot with its edge cue. */
static void fighterEdge(const Vec* view,u8* cue) __naked
{
    view; cue;
    __asm
        push de             ; saved sprite attribute address
        ld e,(hl)
        inc hl
        ld d,(hl)           ; DE = x
        inc hl
        ld c,(hl)
        inc hl
        ld b,(hl)           ; BC = y
        inc hl
        ld a,(hl)
        inc hl
        ld h,(hl)
        ld l,a              ; HL = z
        xor a
        bit 7,d
        jr z,edge_y_sign$
        inc a
    edge_y_sign$:
        bit 7,b
        jr z,edge_z_sign$
        or #2
    edge_z_sign$:
        bit 7,h
        jr z,edge_signs_ready$
        or #4
    edge_signs_ready$:
        push af             ; x < 0, y < 0, behind camera
        push hl
        call edge_abs_de$
        ld h,b
        ld l,c
        ex de,hl
        call edge_abs_de$
        ex de,hl            ; DE = |x|, HL = |y|
        pop bc              ; z
        bit 7,b
        jr nz,edge_choose$
        ld a,b
        or a
        jr nz,edge_screen$
        ld a,c
        cp #34
        jr c,edge_choose$
    edge_screen$:
        push hl
        ld h,b
        ld l,c
        or a
        sbc hl,de           ; z - |x|
        pop hl
        jr c,edge_choose$
        push de
        push hl
        ld h,b
        ld l,c
        ld d,b
        ld e,c
        srl d
        rr e
        srl d
        rr e
        or a
        sbc hl,de           ; z - z/4
        pop de              ; |y|
        or a
        sbc hl,de
        ex de,hl
        pop de              ; |x|
        jr c,edge_choose$
        pop af
        pop hl
        ret
    edge_choose$:
        push hl
        or a
        sbc hl,de
        pop hl
        jr nc,edge_top_bottom$
        call edge_ratio$    ; side: project |y| / |x|
        ld d,a
        add a,a
        add a,d
        ld d,a
        pop af
        ld c,a
        ld a,#94
        bit 1,c
        jr z,edge_side_up$
        add a,d
        jr edge_side_y$
    edge_side_up$:
        sub d
    edge_side_y$:
        pop hl
        ld (hl),a
        inc hl
        ld (hl),#248
        bit 0,c
        jr z,edge_marker$
        ld (hl),#0
        jr edge_marker$
    edge_top_bottom$:
        ex de,hl
        call edge_ratio$    ; top/bottom: project |x| / |y|
        add a,a
        add a,a
        ld d,a
        pop af
        ld c,a
        pop hl
        ld (hl),#1
        bit 1,c
        jr z,edge_top$
        ld (hl),#187
    edge_top$:
        inc hl
        ld a,#124
        bit 0,c
        jr z,edge_top_right$
        sub d
        jr edge_top_x$
    edge_top_right$:
        add a,d
    edge_top_x$:
        ld (hl),a
    edge_marker$:
        inc hl
        ld (hl),#5
        bit 2,c
        ret z
        ld (hl),#7
        ret
    edge_abs_de$:
        bit 7,d
        ret z
        xor a
        sub e
        ld e,a
        sbc a,a
        sub d
        ld d,a
        ret
    edge_ratio$:
        ; Five fractional bits, saturating at 31 for equal axes.
        ld b,#5
        xor a
    edge_ratio_bit$:
        add hl,hl
        sbc hl,de
        jr nc,edge_ratio_ok$
        add hl,de
    edge_ratio_ok$:
        ccf
        rla
        djnz edge_ratio_bit$
        ret
    __endasm;
}

u8 prepareAircraftDisplay(FighterView* views,u8* order,bool* fighterLock)
{
    u8 i,count=0;
    leadFighter=255;
    effectsVisible=false;
    for(i=0;i<EFFECT_SLOTS;++i) effectSat[i*4]=EFFECT_HIDE_Y;
    if(stage<STAGE_CLEAR) {
        u8* center=&effectSat[(EFFECT_SLOTS-1)*4];
        center[0]=27;
        center[1]=220;
        center[2]=5;
        radarBlip(RADAR_SLOT+FIGHTER_COUNT,-ship.x,-ship.z,7);
        for(i=0;i<FIGHTER_COUNT;++i) if(fighters[i].armor) {
            i16 height=fighters[i].pos.y-ship.y;
            u8 pattern=height>16?8:height<-16?9:2;
            if(fighterCounterCharge[i] && (frames&4)) pattern=pattern==2?10:pattern+3;
            radarBlip(RADAR_SLOT+i,fighters[i].pos.x-ship.x,
                      fighters[i].pos.z-ship.z,pattern);
        }
        effectsVisible=true;
    }
    for(i=0;i<FIGHTER_COUNT;++i) {
        if(prepareFighterView(&fighters[i],&views[i])) *fighterLock=true;
        if(stage<STAGE_CLEAR && fighters[i].armor) fighterEdge(&views[i].view,&effectSat[(i*FIGHTER_EFFECTS+1)*4]);
        if((stage==WAVE || mission>1) && leadFighter==255 && fighters[i].armor && views[i].visible) {
            const Vec* v=&views[i].view;
            /* Show the shot window earlier during a lateral crossing. */
            if(v->z>=34 && v->z<512 &&
               absDist(v->x)<=(v->z>>1)+6 && absDist(v->y)<=(v->z>>2)+9) {
                leadFighter=i;
                leadFlight=1+(v->z>>7);
                *fighterLock=true;
            }
        }
        if(views[i].visible) {
            u8 at=count++;
            while(at && views[order[at-1]].view.z<views[i].view.z) {
                order[at]=order[at-1];
                --at;
            }
            order[at]=i;
        }
    }
    return count;
}

void aimInterceptorRound(Vec* step,const Vec* origin,u8 target,u8 framesToTarget)
{
    static const i16 reciprocal[]={256,128,85,64,51};
    const Fighter* fighter=&fighters[target];
    const i8* velocity=&fighterVelocity[target].x;
    const i16* position=&fighter->pos.x;
    const i16* start=&origin->x;
    i16* direction=&step->x;
    i16 scale=reciprocal[framesToTarget-1];
    u8 axis;
    if(!fighter->armor) return;
    for(axis=0;axis<3;++axis)
        direction[axis]=(signedProduct(position[axis]-start[axis],scale)>>8)+velocity[axis];
}
#include "missions_p0.h"
extern u8 rockMask;
void drawAsteroids(void)
{
    u8 i,j,n=0;
    Vec view[ASTEROIDS];
    u8 order[ASTEROIDS];
    for(i=0;i<ASTEROIDS;++i) if(rockMask&(1<<i)) {
        const Vec* rock=&romFlightVisuals.rocks[i];
        view[i].x=cameraDot(rock,viewMatrix)+viewTranslation.x;
        view[i].y=cameraDot(rock,viewMatrix+3)+viewTranslation.y;
        view[i].z=cameraDot(rock,viewMatrix+6)+viewTranslation.z;
        if(view[i].z<43) continue;
        j=n++;
        while(j && view[order[j-1]].z<view[i].z) {
            order[j]=order[j-1];
            --j;
        }
        order[j]=i;
    }
    for(i=0;i<n;++i) {
        Geo3D_SetTranslation(&view[order[i]]);
        if(!Geo3D_DrawRock(ROCK_VERTICES,ROCK_FACES)) {
            geoFault=true;
            return;
        }
    }
}


