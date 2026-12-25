/* Page 0. The mine and the carrier reuse the existing shot and Geo3D paths. */

typedef struct {
    Vec pos;
    u8 width, height, depth, color;
} MissionObject;

static const MissionObject mine[]={
    {{-90,0,35},48,63,112,5}, {{90,0,35},48,52,112,5},
    {{0,0,-98},31,24,12,2}, {{-65,13,-90},15,15,15,9},
    {{65,13,-90},15,15,15,9},
    /* The two coolant units project out from the base's outer walls. */
    {{-151,-13,-52},20,25,28,10}, {{151,-13,-52},20,25,28,10},
    /* Steel crossbeam, jambs and the left/right approach lights. */
    {{0,40,-81},61,7,6,4},
    {{-45,1,-82},8,34,6,4}, {{45,1,-82},8,34,6,4},
    {{-47,2,-89},2,23,1,9}, {{47,2,-89},2,23,1,9},
    {{0,-31,-29},33,2,50,6},
    {{0,0,-111},32,25,2,8},
    {{-110,0,-310},65,55,60,5}, {{106,10,-226},52,47,54,5}
};
static const MissionObject carrier[]={
    {{0,0,0},76,26,179,3}, {{0,38,20},29,17,51,4},
    {{0,0,-190},40,19,15,7}, {{-83,9,-5},15,15,21,9},
    {{83,9,-5},15,15,21,9}, {{-44,0,185},25,22,16,6},
    {{44,0,185},25,22,16,6}, {{-185,10,40},28,17,73,3}
};

enum { MINE_CORE=2, PORT_GUN=3, STARBOARD_GUN, PORT_ENGINE, STARBOARD_ENGINE };
u8 missionHealth[8], mineExposed, missionComplete;
static u8 missionReload, launchDelay;
static u8 missionFaceCache[sizeof(mine)/sizeof(mine[0])];

bool drawWorldQuad(const Vec* world,u8 color);
bool launchEnemyShot(const Vec* pos);
extern Vec impactPosition;
extern u8 impactLife;
extern EnemyShot enemyShots[];
extern volatile u8 geoFault;
extern u8 mission;

static void missionQuad(const MissionObject* object,u8 axis,u8 near,Vec* quad)
{
    static const u8 corners[3][4]={{0,2,6,4},{0,1,5,4},{0,1,3,2}};
    const Vec* p=&object->pos;
    Vec low={p->x-object->width,p->y-object->height,p->z-object->depth};
    Vec high={p->x+object->width,p->y+object->height,p->z+object->depth};
    u8 j,taper=object->color==5?15:0;
    for(j=0;j<4;++j,++quad) {
        u8 code=corners[axis][j]|near;
        i16 inset=(code&2)?taper:0;
        quad->x=(code&1)?high.x-inset:low.x+inset;
        quad->y=(code&2)?high.y:low.y;
        quad->z=(code&4)?high.z:low.z;
    }
}

static bool missionQuadVisible(const Vec* quad)
{
    u8 i;
    i16 nearDepth=20-viewTranslation.z;
    for(i=0;i<4;++i,++quad)
        if(cameraDot(quad,viewMatrix+6)>=nearDepth) return true;
    return false;
}

static void drawMissionObject(const MissionObject* object,u8 index,u8 color)
{
    const Vec* p=&object->pos;
    u8 axis,side=1,slot=index*3+1;
    u8 near=(ship.x>=p->x?1:0)|(ship.y>=p->y?2:0)|(ship.z>=p->z?4:0);
    u8 key=(color<<3)|near;
    bool changed=missionFaceCache[index]!=key;
    /* A conservative depth bound for every vertex of the tapered box. */
    i16 reach=(i16)object->width+object->height+object->depth;
    if(cameraDot(p,viewMatrix+6)+viewTranslation.z+reach<20) return;
    for(axis=0;axis<3;++axis,++slot) {
        Vec quad[4];
        u8 shade=axis==2 && color==5?1:color;
        u8 skipped=0;
        if(!changed) skipped=Geo3D_DrawResidentHullQuad(slot);
        if(changed || skipped) {
            missionQuad(object,axis,near&side,quad);
            if(changed) {
                Geo3D_ReplaceHullQuad(quad,slot,shade);
                skipped=Geo3D_DrawResidentHullQuad(slot);
            }
            if(skipped==255) {
                geoFault=true;
                return;
            }
            if(skipped && missionQuadVisible(quad) && !drawWorldQuad(quad,shade)) return;
        }
        side<<=1;
    }
    missionFaceCache[index]=key;
}

static bool missionBox(const MissionObject* object,const Vec* origin,const Vec* step,i16* depth,i16 maximum)
{
    const Vec* p=&object->pos;
    HitBox box={{p->x-object->width,p->y-object->height,p->z-object->depth},
                {p->x+object->width,p->y+object->height,p->z+object->depth}};
    return rayHits(&box,origin,step,depth,maximum);
}

static void updateMission(const MissionObject* objects)
{
    u8 gun=ship.x<0?PORT_GUN:STARBOARD_GUN;
    if((mission==2 || missionHealth[MINE_CORE]) && !fighters[0].armor && !fighters[0].burstLife &&
       launchDelay && !--launchDelay) {
        static const Fighter reinforcement={{0,10,-220},2,0,28,0,0,false};
        Mem_Copy(&reinforcement,&fighters[0],sizeof(reinforcement));
        if(mission==2) fighters[0].pos.x=-110;
        fighterVelocity[0]=(FighterVelocity){0,0,-20};
        fighterCounterCharge[0]=0;
        launchDelay=mission==2?0:140;
    }
    if(missionReload) --missionReload;
    if(!missionReload && missionHealth[gun] && ship.z<75 &&
       ship.z>-415 && absDist(ship.y)<100 && absDist(ship.x)<275) {
        if(launchEnemyShot(&objects[mission==3 && ship.x<-140?7:gun].pos)) missionReload=38;
    }
}

bool missionAction(u8 action, void* data)
{
    EnemyShot* shot=data;
    const MissionObject* objects=mission==2?mine:carrier;
    u8 count=mission==2?7:8;
    u8 i,hit=255;
    i16 best=action==MISSION_AIM?2400:256;
    switch(action) {
    case MISSION_SETUP:
        Mem_Set(255,missionFaceCache,sizeof(missionFaceCache));
        Geo3D_BeginResidentHull();
        missionHealth[MINE_CORE]=mission==2?4:3;
        missionHealth[PORT_GUN]=missionHealth[STARBOARD_GUN]=2;
        missionHealth[PORT_ENGINE]=missionHealth[STARBOARD_ENGINE]=mission==3?3:2;
        mineExposed=missionComplete=missionReload=0;
        fighters[0].armor=fighters[0].burstLife=fighterCounterCharge[0]=0;
        launchDelay=55;
        return false;
    case MISSION_UPDATE:
        updateMission(objects);
        return false;
    case MISSION_DRAW:
        if(mission==2) count=sizeof(mine)/sizeof(mine[0]);
        for(i=0;i<count;++i) {
            if(i>=MINE_CORE && i<=STARBOARD_ENGINE && !missionHealth[i]) continue;
            u8 color=objects[i].color;
            if(mission==2) {
                if(i==(mineExposed?13:MINE_CORE)) continue;
                if((i==10 || i==11) && !missionHealth[i-7]) color=13;
            }
            drawMissionObject(&objects[i],i,color);
        }
        return false;
    case MISSION_SOLID: {
        static const Vec still={0,0,0};
        static const u8 solid[]={0,1,14,15};
        i16 depth;
        for(i=0;i<sizeof(solid);++i)
            if(missionBox(&mine[solid[i]],data,&still,&depth,0)) return true;
        return false;
    }
    case MISSION_COVER:
        for(i=14;i<16;++i) {
            Vec end={(shot->pos.x>>4),(shot->pos.y>>4),(shot->pos.z>>4)};
            Vec start={(shot->pos.x-shot->step.x)>>4,(shot->pos.y-shot->step.y)>>4,(shot->pos.z-shot->step.z)>>4};
            Vec step={end.x-start.x,end.y-start.y,end.z-start.z};
            i16 depth;
            if(missionBox(&mine[i],&start,&step,&depth,256)) return true;
        }
        return false;
    }
    for(i=MINE_CORE;i<=STARBOARD_ENGINE;++i) {
        i16 depth;
        if(!missionHealth[i]) continue;
        if(mission==2) {
            if(i==MINE_CORE && !mineExposed) continue;
        } else if(i>=PORT_ENGINE && ship.z<215) continue;
        if(missionBox(&objects[i],&shot->pos,&shot->step,&depth,best)) {
            best=depth;
            hit=i;
        }
    }
    if(hit==255) return false;
    if(action==MISSION_ROUND) {
        impactPosition=objects[hit].pos;
        impactLife=--missionHealth[hit]?5:16;
        if(mission==2) {
            mineExposed=!(missionHealth[PORT_ENGINE]|missionHealth[STARBOARD_ENGINE]);
            if(!missionHealth[MINE_CORE]) missionComplete=1;
        } else if(!(missionHealth[PORT_ENGINE]|missionHealth[STARBOARD_ENGINE])) {
            missionComplete=1;
        }
    }
    return true;
}
