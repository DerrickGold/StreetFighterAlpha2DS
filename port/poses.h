#pragma once
#include "sdd1.h"

enum { SFA_FIGHTERS = 19, SFA_POSE_LIMIT = 3072 };
bool SfaPoseBoot(const char *path, Sdd1Read *rom, Sdd1Progress *progress);
bool SfaPosePair(unsigned left, unsigned right);
bool SfaPoseRead(uint32_t offset, unsigned bytes, uint8_t *dst);
void SfaPoseReset(void);
extern volatile unsigned g_pose_pair, g_pose_bytes, g_pose_hits, g_pose_lz;

