#include "snesrecomp/game/cpu.h"

// Keep both observed 8-bit index return paths in the AOT registry.
// --host-source scans this file. These are stack continuations of
// DA:DB9D and DA:DB65, invisible to direct-call reachability.
extern RecompReturn bank_DA_DAFC_M0X1(CpuState *);
extern RecompReturn bank_DA_DB01_M0X1(CpuState *);

// Preserve stage load and player-skipped result resumes.
extern RecompReturn bank_C0_B6B7_M0X0(CpuState *);
extern RecompReturn bank_C0_0A83_M1X1(CpuState *);

// Continue fades out across frames via C0:067D before this return.
extern RecompReturn bank_C0_15F4_M1X1(CpuState *);
