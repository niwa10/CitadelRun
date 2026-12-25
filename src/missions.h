enum { MISSION_SETUP, MISSION_UPDATE, MISSION_DRAW, MISSION_ROUND, MISSION_AIM, MISSION_COVER, MISSION_SOLID };
extern u8 mission;
bool missionAction(u8 action, void* data);
