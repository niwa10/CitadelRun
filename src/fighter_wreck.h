i8 targetShipBanked(const Vec* origin,const Vec* ray,i16 best,i16* contact,bool aftShot);
void setInterceptorMatrix(const i16* view,const Vec* center,u8 heading,i8 pitch,i8 bank,u8 wreckRoll);
bool roundHitsBanked(const Vec* origin,const Vec* step,const Vec* target,i16 width,i16 height);
void aimInterceptorRound(Vec* step,const Vec* origin,u8 target,u8 framesToTarget);
