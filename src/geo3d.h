#ifndef CITADEL_GEO3D_H
#define CITADEL_GEO3D_H

#include "msxgl.h"

typedef struct { i16 x, y, z; } GeoVertex;
typedef struct { i16 x, y; } GeoPoint;
typedef struct { u8 v[4], color; } GeoFace;

#define GEO_NEAR 1

bool Geo3D_Detect(void);
void Geo3D_SetView(u16 focal, i16 cx, i16 cy, i16 near, i16 width, i16 height);
void Geo3D_SetMatrix(const i16* matrix, const GeoVertex* translation);
void Geo3D_SetTranslation(const GeoVertex* translation);
void Geo3D_SetIdentity(void);
bool Geo3D_ProjectDepth(const GeoVertex* vertex, i16* depth);
bool Geo3D_HasMeshRanges(void);
void Geo3D_BeginHullFrame(u16 pageY);
bool Geo3D_DrawHullQuad(const GeoVertex* v,u8 color);
void Geo3D_BeginResidentHull(void);
void Geo3D_StoreHullQuad(const GeoVertex* v,u8 slot,u8 color);
void Geo3D_ReplaceHullQuad(const GeoVertex* v,u8 slot,u8 color);
void Geo3D_SelectHullQuad(u8 slot);
u8 Geo3D_DrawResidentHullQuad(u8 slot);
void Geo3D_StoreScorch(const GeoVertex* vertices,u8 slot);
u8 Geo3D_DrawScorch(u8 slot);
void Geo3D_LoadInterceptor(const GeoVertex* vertices,u8 vertexCount,
                           const GeoFace* faces,u8 faceCount);
bool Geo3D_DrawInterceptor(u8 vertexCount,u8 faceCount);
void Geo3D_LoadRock(const GeoVertex* vertices,u8 vertexCount,
                    const GeoFace* faces,u8 faceCount);
bool Geo3D_DrawRock(u8 vertexCount,u8 faceCount);
void Geo3D_LoadPlayer(const i8 (*vertices)[3],u8 vertexCount,
                     const GeoFace* faces,u8 faceCount);
bool Geo3D_DrawPlayer(u8 vertexCount,u8 faceCount,i16 centerY,i16 worldCenterY);

#endif
