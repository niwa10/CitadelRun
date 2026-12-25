#include "geo3d.h"

/* Geo3D on the internal V9968 I/O block, base port 98h. */
__sfr __at(0x9d) geoIndex;
__sfr __at(0x9f) geoData;

static u8 readReg(u8 index)
{
    geoIndex=index;
    return geoData;
}

static void writeReg(u8 index, u8 value)
{
    geoIndex=index;
    geoData=value;
}

bool Geo3D_HasMeshRanges(void)
{
    return readReg(0x49)==0x20;
}

bool Geo3D_Detect(void)
{
    u8 original=readReg(0x44);
    u8 first, second;

    /* COLOR is read/write on both revisions. An open bus must fail this test. */
    writeReg(0x44,0x55);
    first=readReg(0x44);
    writeReg(0x44,0xaa);
    second=readReg(0x44);
    writeReg(0x44,original);
    return first==0x55 && second==0xaa;
}

static void writeWord(i16 value)
{
    geoData=(u8)value;
    geoData=(u8)((u16)value>>8);
}

void Geo3D_SetView(u16 focal, i16 cx, i16 cy, i16 near, i16 width, i16 height)
{
    geoIndex=0x18;
    writeWord(focal);
    writeWord(cx);
    writeWord(cy);
    writeWord(near);
    writeWord(width);
    writeWord(height);
}

void Geo3D_SetMatrix(const i16* matrix, const GeoVertex* translation) __naked
{
    matrix; translation;
    __asm
        xor a
        out (0x9d),a
        ld bc,#0x129f
        otir
        ex de,hl
        ld b,#6
        otir
        ret
    __endasm;
}

void Geo3D_SetTranslation(const GeoVertex* translation) __naked
{
    translation;
    __asm
        ld a,#0x12
        out (0x9d),a
        ld bc,#0x069f
        otir
        ret
    __endasm;
}

void Geo3D_SetIdentity(void)
{
    static const i16 identity[9]={16384,0,0,0,16384,0,0,0,16384};
    static const GeoVertex zero={0,0,0};
    Geo3D_SetMatrix(identity,&zero);
}

/* SDCC Z80 ABI v1 passes the vertex in HL and the result in DE.
   Only signed depth is needed for sorting. */
bool Geo3D_ProjectDepth(const GeoVertex* vertex, i16* depth) __naked
{
    vertex;
    depth;
    __asm
        ld a,#0x24
        out (0x9d),a
        ld bc,#0x069f
        otir
        ld b,#0
    geo_poll:
        in a,(0x9d)
        and #0x08
        jr z,geo_read
        djnz geo_poll
        xor a
        ret
    geo_read:
        ld a,#0x34
        out (0x9d),a
        ex de,hl
        ld bc,#0x029f
        inir
        ld a,#1
        ret
    __endasm;
}

static void writeDeckVertices(const GeoVertex* v) __naked
{
    v;
    __asm
        ld a,#0x50
        out (0x9d),a
        ld bc,#0x189f
        otir
        ret
    __endasm;
}

static void writeDeckFace(u8 first,u8 color) __naked
{
    first; color;
    __asm
        ld b,a
        ld a,#0x52
        out (0x9d),a
        bit 7,l
        jr nz,quad_reverse$
        ld a,b
        out (0x9f),a
        inc a
        out (0x9f),a
        inc a
        out (0x9f),a
        inc a
        out (0x9f),a
        jr quad_normals$
    quad_reverse$:
        ld a,b
        add a,#2
        out (0x9f),a
        dec a
        out (0x9f),a
        dec a
        out (0x9f),a
        add a,#3
        out (0x9f),a
    quad_normals$:
        xor a
        out (0x9f),a
        out (0x9f),a
        out (0x9f),a
        out (0x9f),a
        out (0x9f),a
        out (0x9f),a
        ld a,l
        and #15
        out (0x9f),a
        ret
    __endasm;
}

void Geo3D_BeginHullFrame(u16 pageY)
{
    if(Geo3D_HasMeshRanges()) {
        writeReg(0x54,0);
        writeReg(0x55,0);
        writeReg(0x56,0);
    }
    writeReg(0x42,4);
    writeReg(0x59,2);
    writeReg(0x45,0);
    writeReg(0x46,(u8)pageY);
    writeReg(0x47,(u8)(pageY>>8));
}

static bool runHullQuad(void)
{
    const volatile u8* const jiffy=(const volatile u8*)0xfc9e;
    u8 start=*jiffy;
    writeReg(0x48,3);
    while(geoIndex&1) {
        if((u8)(*jiffy-start)>=120) return false;
    }
    return true;
}

bool Geo3D_DrawHullQuad(const GeoVertex* v,u8 color)
{
    writeReg(0x40,0);
    writeReg(0x58,0);
    Geo3D_StoreHullQuad(v,0,color);
    return runHullQuad();
}

void Geo3D_BeginResidentHull(void)
{
    writeReg(0x6f,0);
    writeReg(0x55,0);
    writeReg(0x57,0);
    writeReg(0x6a,0);
    writeReg(0x6d,0);
    /* Slot zero remains available for CPU-clipped faces. */
    writeReg(0x40,4);
    writeReg(0x58,2);
}

void Geo3D_StoreHullQuad(const GeoVertex* v,u8 slot,u8 color)
{
    u8 first=slot*4;
    writeDeckVertices(v);
    writeDeckFace(first,color);
    writeDeckFace(first,color|0x80);
}

void Geo3D_ReplaceHullQuad(const GeoVertex* v,u8 slot,u8 color)
{
    writeReg(0x40,slot*4);
    writeReg(0x58,slot*2);
    Geo3D_StoreHullQuad(v,slot,color);
}

void Geo3D_SelectHullQuad(u8 slot)
{
    writeReg(0x54,slot*4);
    writeReg(0x56,slot*2);
}

u8 Geo3D_DrawResidentHullQuad(u8 slot) __naked
{
    slot;
    __asm
        ; Write VFIRST (slot*4) and FFIRST (slot*2) in a single sequence.
        add a,a
        ld b,a
        ld a,#0x54
        out (0x9d),a
        ld a,b
        add a,a
        out (0x9f),a
        xor a
        out (0x9f),a
        ld a,b
        out (0x9f),a
        ld a,(0xfc9e)
        ld c,a
        ld a,#0x48
        out (0x9d),a
        ld a,#3
        out (0x9f),a
    resident_poll:
        in a,(0x9d)
        rrca
        jr nc,resident_done
        ld a,(0xfc9e)
        sub c
        cp #120
        jr c,resident_poll
        ld a,#255
        ret
    resident_done:
        ld a,#0x4a
        out (0x9d),a
        in a,(0x9f)
        ret
    __endasm;
}

/* The player occupies the first 91 vertices and 94 faces in these banks. */
#define SCORCH_MESH_OFFSET 128

void Geo3D_StoreScorch(const GeoVertex* vertices,u8 slot)
{
    u8 first=SCORCH_MESH_OFFSET+slot*4;
    u8 winding,i;
    writeReg(0x68,2);
    writeReg(0x40,first);
    writeDeckVertices(vertices);
    writeReg(0x6c,1);
    writeReg(0x58,SCORCH_MESH_OFFSET+slot*2);
    writeReg(0x6f,1);
    geoIndex=0x52;
    for(winding=0;winding<2;++winding) {
        geoData=first+(winding?2:0);
        geoData=first+1;
        geoData=first+(winding?0:2);
        geoData=first+3;
        geoData=0xaa;
        for(i=0;i<7;++i) geoData=0;
    }
    writeReg(0x6f,0);
    writeReg(0x68,0);
    writeReg(0x6c,0);
}

u8 Geo3D_DrawScorch(u8 slot)
{
    u8 skipped;
    geoIndex=0x54;
    geoData=SCORCH_MESH_OFFSET+slot*4;
    geoData=2;
    geoData=SCORCH_MESH_OFFSET+slot*2;
    geoData=1;
    skipped=runHullQuad()?readReg(0x4a):255;
    writeReg(0x57,0);
    return skipped;
}

void Geo3D_LoadInterceptor(const GeoVertex* vertices,u8 vertexCount,
                           const GeoFace* faces,u8 faceCount)
{
    u8 i,j;
    /* A single resident model in bank 1. The draw matrix supplies heading. */
    writeReg(0x68,1);
    writeReg(0x40,0);
    writeReg(0x58,128);
    writeReg(0x6f,1);
    geoIndex=0x50;
    for(i=0;i<vertexCount;++i) {
        writeWord(vertices[i].x);
        writeWord(vertices[i].y);
        writeWord(vertices[i].z);
    }
    geoIndex=0x52;
    for(i=0;i<faceCount;++i) {
        for(j=0;j<4;++j) geoData=faces[i].v[j];
        geoData=0x55;
        writeWord(0);
        writeWord(0);
        writeWord(0);
        geoData=faces[i].color;
    }
    writeReg(0x6f,0);
    writeReg(0x68,0);
}

bool Geo3D_DrawInterceptor(u8 vertexCount,u8 faceCount)
{
    writeReg(0x54,0);
    writeReg(0x55,1);
    writeReg(0x56,128);
    writeReg(0x42,vertexCount);
    writeReg(0x59,faceCount);
    return runHullQuad();
}

void Geo3D_LoadRock(const GeoVertex* vertices,u8 vertexCount,
                    const GeoFace* faces,u8 faceCount)
{
    u8 i,j;
    /* Bank 1, after the eight interceptor orientations. */
    writeReg(0x68,1);
    writeReg(0x40,112);
    writeReg(0x58,224);
    writeReg(0x6f,1);
    geoIndex=0x50;
    for(i=0;i<vertexCount;++i,++vertices) {
        writeWord(vertices->x);
        writeWord(vertices->y);
        writeWord(vertices->z);
    }
    geoIndex=0x52;
    for(i=0;i<faceCount;++i,++faces) {
        for(j=0;j<4;++j) geoData=112+faces->v[j];
        geoData=0x55;
        writeWord(0);
        writeWord(0);
        writeWord(0);
        geoData=faces->color;
    }
    writeReg(0x6f,0);
    writeReg(0x68,0);
}

bool Geo3D_DrawRock(u8 vertexCount,u8 faceCount)
{
    writeReg(0x54,112);
    writeReg(0x55,1);
    writeReg(0x56,224);
    writeReg(0x42,vertexCount);
    writeReg(0x59,faceCount);
    return runHullQuad();
}

void Geo3D_LoadPlayer(const i8 (*vertices)[3],u8 vertexCount,
                     const GeoFace* faces,u8 faceCount)
{
    u8 i,j;
    /* Vertex bank 2 and face bank 1 leave all three resident models intact. */
    writeReg(0x68,2);
    writeReg(0x40,0);
    writeReg(0x6c,1);
    writeReg(0x58,0);
    writeReg(0x6f,1);
    geoIndex=0x50;
    for(i=0;i<vertexCount;++i,++vertices)
        for(j=0;j<3;++j) writeWord((*vertices)[j]);
    geoIndex=0x52;
    for(i=0;i<faceCount;++i,++faces) {
        u8 side;
        /* Keep both windings so thin wings and facets survive full banking. */
        for(side=0;side<2;++side) {
            const u8* v=faces->v;
            geoData=v[0];
            if(!side) {
                geoData=v[1]; geoData=v[2]; geoData=v[3];
            } else if(v[2]==v[3]) {
                geoData=v[2]; geoData=v[1]; geoData=v[1];
            } else {
                geoData=v[3]; geoData=v[2]; geoData=v[1];
            }
            geoData=0xaa;
            writeWord(0);
            writeWord(0);
            writeWord(0);
            geoData=faces->color;
        }
    }
    writeReg(0x6f,0);
    writeReg(0x68,0);
    writeReg(0x6c,0);
}

bool Geo3D_DrawPlayer(u8 vertexCount,u8 faceCount,i16 centerY,i16 worldCenterY)
{
    bool ok;
    geoIndex=0x1c;
    writeWord(centerY);
    writeReg(0x54,0);
    writeReg(0x55,2);
    writeReg(0x56,0);
    writeReg(0x57,1);
    writeReg(0x42,vertexCount);
    writeReg(0x59,faceCount*2);
    ok=runHullQuad();
    writeReg(0x57,0);
    geoIndex=0x1c;
    writeWord(worldCenterY);
    return ok;
}
