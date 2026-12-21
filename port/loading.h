#pragma once
void SfaLoadingBegin(void);
void SfaLoadingRom(unsigned bytes);
void SfaLoadingStage(unsigned done, unsigned total);
void SfaLoadingFighters(unsigned done, unsigned total);
void SfaLoadingEnd(int success);
