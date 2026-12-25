#define SCORCH_REGIONS (PART_COUNT+1)
#define SCORCH_COUNT (SCORCH_REGIONS*2)

extern Vec faceCenter[FACE_COUNT],faceNormal[FACE_COUNT];
extern i32 facePlane[FACE_COUNT];
extern u8 scorchMask[FACE_COUNT];
extern Vec scorches[SCORCH_COUNT][4];

i32 signedProduct(i16 a,i16 b);
i32 signedDot(const Vec* v,const i16* row);
void rebuildHull(void);
void scarHull(u8 part,const Vec* origin,const Vec* step,i16 depth,u8 armor);
