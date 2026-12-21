#include <stdio.h>
#include <stdlib.h>
#include <nds/arm9/console.h>
#include <string.h>

#include "snesds.h"
#include "snesds_shared.h"
#include "snesrecomp/game/bootstrap.h"
#include "snesrecomp/game/cpu.h"
#include "snesrecomp/game/generated_support.h"
#include "snesrecomp/game/runtime.h"
#include "snesrecomp/game_runtime.h"
#include "snesrecomp/runner.h"
#include "snesrecomp/platform_hooks.h"
#include "funcs.h"
#include "poses.h"
#include "loading.h"

static const SnesRunnerApi *s_api;
static uint32_t s_resume_pc, s_nmi_vector, s_irq_vector;
static bool s_parked;
static bool s_inside_main;
static void *s_host_sp, *s_game_sp;
extern bool g_fail;

volatile uint32_t g_sfa2_frame;
volatile uint32_t g_task_pc, g_task_sp, g_poll_sp, g_task_count;
volatile uint32_t g_sfa2_nmis;
volatile uint32_t g_sfa2_irqs;
volatile uint32_t g_sfa2_last_pc;
volatile uint32_t g_sfa2_dispatch_source;
volatile uint32_t g_sfa2_failure;

__attribute__((noreturn, cold))
static void ReportFailure(unsigned code, const char *reason, const SrRunnerEvent *event)
{
    g_sfa2_failure = code;
    g_sfa2_last_pc = event ? event->pc24 : s_resume_pc;
    if (event) g_sfa2_dispatch_source = event->source_pc24;

#if SNESDS_VIDEO_SPLIT_LCD
    SnesDs_VideoHalt();
#endif
    // The stats panel leaves only two scrollable lines. Give the report
    // the whole bottom screen so the platform's abort footer cannot erase it.
    consoleSetWindow(NULL, 0, 0, 32, 24);
    consoleClear();
    printf("SFA2DS halted  code %u\n%s\nFrame %lu\n", code, reason, (unsigned long)g_sfa2_frame);
    if (event) {
        printf("Runtime %u  %s\n", (unsigned)event->error_code, event->label ? event->label : "");
        printf("Source %06lx  Target %06lx\n", (unsigned long)event->source_pc24,
               (unsigned long)event->pc24);
    }
    printf("Resume %06lx\n", (unsigned long)s_resume_pc);
    printf("A %04x  X %04x  Y %04x\nS %04x  DB %02x  M%u X%u\n",
           g_cpu.A, g_cpu.X, g_cpu.Y, g_cpu.S, g_cpu.DB, g_cpu.m_flag, g_cpu.x_flag);
    fflush(stdout);
    abort();
}

__attribute__((noreturn))
static void Fail(unsigned code, const char *reason)
{
    ReportFailure(code, reason, NULL);
}

// The compact runtime normally warns and returns on missing jumps.
// Returning from a skipped JSR can leave a guest return address on S.
void SfaMissing(uint32_t source, uint32_t target)
{
    SrRunnerEvent event = {
        .source_pc24 = source, .pc24 = target, .label = "uncompiled target",
    };
    ReportFailure(12, "missing dispatch", &event);
}

static void Observe(void *data, SrRunnerHandle *runner, const SrRunnerEvent *event)
{
    (void)data;
    (void)runner;
    if (event->type != SR_EVENT_ERROR) return;
    ReportFailure(10, "SNES runtime error", event);
}

static void Suspend(void *unused)
{
    (void)unused;
    SnesDs_CoroutineSwitch(&s_game_sp, s_host_sp);
}

/* A host tick can continue a suspended polling loop within the same CPU
 * activation. The runtime preserves the active return scopes over the yield. */
static void PollWait(CpuState *cpu, uint32_t pc, uint32_t address, uint32_t width)
{
    (void)address;
    (void)width;
    if (cpu != &g_cpu || cpu->emulation || !s_inside_main)
        Fail(1, "poll wait outside native mainline");
    s_resume_pc = pc;
    g_poll_sp = cpu->S | ((uint32_t)cpu->D << 16);
    cpu_yield_execution(Suspend, NULL);
}

static void Checkpoint(CpuState *cpu, uint32_t pc)
{
    (void)cpu;
    s_resume_pc = pc;
    if (g_fail) Fail(2, "runtime stopped execution");
}

// An SFA2 task changes S before it returns. Never keep the old task's
// paired host return alive across an arbitrary number of task switches.
static uint32_t s_next_task, s_switch_pc;

static uint16_t Pull(CpuState *cpu, bool wide)
{
    uint16_t value = cpu_read8(cpu, 0, ++cpu->S);
    if (wide) value |= (uint16_t)cpu_read8(cpu, 0, ++cpu->S) << 8;
    return value;
}

void SfaRestore(CpuState *cpu, int from_start)
{
    if (from_start) {
        cpu_write8(cpu, 0, cpu->D + 0xa1, cpu->X);
        cpu_write8(cpu, 0, cpu->D + 0x30 + cpu->X, 3);
        cpu->S = cpu->A = cpu_read16(cpu, 0, cpu->D + 0x34 + cpu->X);
    }
    // PLP, PLY, PLX at C0:0141. X width is saved by the suspended task.
    cpu->P = Pull(cpu, false);
    cpu_p_to_mirrors(cpu);
    cpu->Y = Pull(cpu, !cpu->x_flag);
    cpu->X = Pull(cpu, !cpu->x_flag);
    cpu->_flag_Z = !cpu->X;
    cpu->_flag_N = !!(cpu->X & (cpu->x_flag ? 0x80u : 0x8000u));
}

RecompReturn SfaSwitch(CpuState *cpu, uint32_t pc)
{
    s_next_task = 0xc00000u | (uint16_t)(Pull(cpu, true) + 1);
    s_switch_pc = pc;
    if (cpu->S >= 0x1e80 && cpu->S < 0x1ec0) {
        g_task_pc = s_next_task;
        g_task_sp = cpu->S | ((uint32_t)cpu->D << 16);
        ++g_task_count;
    }
    return RECOMP_RETURN_PARKED_WAIT;
}

static void Mainline(void)
{
    uint32_t target = 0;
    do {
        s_next_task = 0;
        CpuReturnScope scope;
        cpu_reset_scope_begin(&scope, &g_cpu);
        g_cpu.host_return_valid = 0;
        RecompReturn result = target
            ? cpu_dispatch_pc_from(&g_cpu, target, g_cpu.S, s_switch_pc)
            : I_RESET_M1X1(&g_cpu);
        if (result == RECOMP_RETURN_TAILCALL)
            result = cpu_dispatch_pc_from(&g_cpu, g_tailcall_pc24,
                                          g_tailcall_miss_s, g_tailcall_src24);
        cpu_return_scope_end(&scope);
        if (result != RECOMP_RETURN_PARKED_WAIT) Fail(3, "unexpected task return");
        target = s_next_task;
    } while (target);
    s_parked = true;
    Suspend(NULL);
    Fail(4, "resumed a retired mainline");
}

/* Use the saved guest stack and PC to enter the compiled hardware vector. */
static void Interrupt(uint32_t vector, SrInterruptKind kind)
{
    cpu_mirrors_to_p(&g_cpu);
    const CpuState saved = g_cpu;
    const uint32_t interrupted_pc = s_resume_pc;
    cpu_push_interrupt_frame(&g_cpu);
    cpu_write16(&g_cpu, 0, (uint16_t)(g_cpu.S + 2u), (uint16_t)interrupted_pc);
    g_cpu.PB = (uint8_t)(vector >> 16);
    g_cpu.host_return_valid = 0;
    g_cpu.P = (uint8_t)((g_cpu.P | CPU_P_I) & ~CPU_P_D);
    cpu_p_to_mirrors(&g_cpu);
    RtlGameEmitInterrupt(kind, SR_EVENT_INTERRUPT_ENTER, vector, 0,
                         SR_INTERRUPT_SCANLINE_UNKNOWN, "compiled-interrupt");
    const RecompReturn result = cpu_dispatch_pc_from(&g_cpu, vector, saved.S, interrupted_pc);
    RtlGameEmitInterrupt(kind, SR_EVENT_INTERRUPT_EXIT, vector, 0,
                         SR_INTERRUPT_SCANLINE_UNKNOWN, "compiled-interrupt");
    if (result == RECOMP_RETURN_PARKED_WAIT && !g_fail) {
        if (g_cpu_return_scope) Fail(5, "parked interrupt left a return scope");
        s_parked = true;
        return;
    }
    g_cpu.PB = saved.PB;
    g_cpu.host_return_valid = saved.host_return_valid;
    cpu_mirrors_to_p(&g_cpu);
    if (result != RECOMP_RETURN_NORMAL || g_fail)
        Fail(6, "interrupt did not complete");
}
static void Irq(void *context, uint32_t line)
{
    (void)context;
    (void)line;
    if (!g_cpu._flag_I) {
        Interrupt(s_irq_vector, SR_INTERRUPT_IRQ);
        ++g_sfa2_irqs;
    }
}

static void ResumeMain(void)
{
    if (!s_parked) {
        s_inside_main = true;
        SnesDs_CoroutineSwitch(&s_host_sp, s_game_sp);
        s_inside_main = false;
    }
    if (s_parked) s_resume_pc = g_cpu_wait_resume_pc24;
}

// The final visible-line IRQ tests $1A99 before uploading OAM. The
// scheduler clears it after consuming this NMI's input. Deferring that
// work until the next host frame loses alternate button edges.
static void RunFrame(void)
{
    if (s_resume_pc != 0xc000fd) ResumeMain();
    if (RtlGameFrameBegin() < 0) Fail(7, "frame begin");
    const int transition = RtlGameFrameComplete(RTL_GAME_FRAME_DISPATCH_NMI_IF_ENABLED);
    if (transition < 0) Fail(8, "frame completion");
    if (transition & RTL_GAME_FRAME_NMI_ENTERED) {
        Interrupt(s_nmi_vector, SR_INTERRUPT_NMI);
        ++g_sfa2_nmis;
        if (s_resume_pc == 0xc000fd && g_ram[0x1a99]) ResumeMain();
    }
    // The fight setup task precedes the controllable round. The two
    // fighter IDs are at $07a2 and $0a22. Never open a file from
    // an attack or a first-use animation request.
    if (g_ram[0xc8] == 2 && g_ram[0xc9] == 4 && g_ram[0xca] == 4 && !g_ram[0xcb])
        SfaPosePair(g_ram[0x7a2], g_ram[0xa22]);
    ++g_sfa2_frame;
    g_sfa2_last_pc = s_resume_pc;
}

static void DrawFrame(void)
{
    SrRunnerHandle *runner = RtlGameRunner();
    SrGenerationSnapshot generation = {.struct_size = SR_GENERATION_SNAPSHOT_V2_SIZE};
    const SrPpuFramePolicy policy = {.struct_size = SR_PPU_FRAME_POLICY_V2_SIZE};
    if (s_api->query_generations(runner, &generation) != SR_RESULT_OK ||
        RtlGameApplyPpuFramePolicy(&policy) != SR_RESULT_OK)
        Fail(9, "PPU frame policy");
    const SrPpuScanoutRequest request = {
        .struct_size = SR_PPU_SCANOUT_REQUEST_V2_SIZE,
        .lifetime_generation = generation.lifetime_generation,
#ifdef SR_PPU_SCANOUT_IRQ_HDMA
        .flags = SR_PPU_SCANOUT_IRQ_HDMA,
#endif
        .irq_callback = Irq,
    };
    SrPpuScanoutResult result = {.struct_size = SR_PPU_SCANOUT_RESULT_V2_SIZE};
    if (s_api->run_ppu_scanout(runner, &request, &result) != SR_RESULT_OK)
        Fail(11, "PPU scanout");
}

static bool Boot(void)
{
    s_api = sr_runner_get_api(SR_RUNNER_ABI_VERSION);
    if (!s_api) return false;
    /* The native-mode vectors, read through the helper that works paged or resident. */
    uint8_t nmi[2], irq[2];
    if (!RtlReadRom(RtlRomOffset(0xffea), nmi, sizeof nmi) ||
        !RtlReadRom(RtlRomOffset(0xffee), irq, sizeof irq)) return false;
    s_nmi_vector = nmi[0] | (uint32_t)nmi[1] << 8;
    s_irq_vector = irq[0] | (uint32_t)irq[1] << 8;
    // Private emulator cartridges may supply a host-built cache. On
    // hardware the verified external ROM is the source on first use.
    if (!Sdd1Boot("nitro:/sfa2.bin", NULL, NULL)) {
        if (!Sdd1Boot("fat:/sfa2v1.bin", RtlReadRom, SfaLoadingStage))
            printf("Using live S-DD1\n");
    }
    if (!SfaPoseBoot("nitro:/poses.bin", NULL, NULL) &&
        !SfaPoseBoot("fat:/sfapos1.bin", RtlReadRom, SfaLoadingFighters))
        printf("Using on-demand poses\n");
    RtlReset(1);
    cpu_state_init(&g_cpu, g_ram);
    const SrEventSubscription events = {
        .struct_size = SR_EVENT_SUBSCRIPTION_V2_SIZE,
        .event_mask = SR_EVENT_MASK_ERROR,
        .callback = Observe,
    };
    uint64_t token;
    if (s_api->subscribe_events(RtlGameRunner(), &events, &token) != SR_RESULT_OK)
        return false;
#if SNESDS_STOCK_RAM
    s_game_sp = SnesDs_CoroutinePrepare((void *)SNESDS_STOCK_GAME_STACK_ADDR,
                                      SNESDS_STOCK_GAME_STACK_SIZE, Mainline);
#else
    const size_t size = 112u * 1024u;
    void *stack = malloc(size);
    if (!stack) return false;
    s_game_sp = SnesDs_CoroutinePrepare(stack, size, Mainline);
#endif
    return s_game_sp != NULL;
}

static const RtlGameIdentity kIdentity = {
    .struct_size = RTL_GAME_IDENTITY_V1_SIZE,
    .game_id = "sfa2",
    .display_name = "Street Fighter Alpha 2",
    .save_name_prefix = "sfa2",
};

// The sound bootstrap waits for $4210 to go low, high, then reads it
// once more. Yield on the rising edge while the main frame loop is idle.
static int ReadNmi(const RtlRdnmiReadContext *context)
{
    static unsigned phase;
    if (!s_inside_main || s_resume_pc == 0xc000fd) return -1;
    unsigned step = phase;
    phase = (phase + 1) % 3;
    if (step != 1) return 2;
    s_resume_pc = 0x00f6fe;
    cpu_yield_execution(Suspend, NULL);
    return 0x82;
}

static const RtlGameExecutionApi kExecution = {
    .struct_size = RTL_GAME_EXECUTION_API_V4_SIZE,
    .run_frame = RunFrame,
    .draw_ppu_frame = DrawFrame,
    .execution_checkpoint = Checkpoint,
    .poll_wait = PollWait,
    .read_rdnmi = ReadNmi,
};

static const RtlGameModule kModule = {
    .abi_version = RTL_GAME_MODULE_ABI_VERSION,
    .struct_size = RTL_GAME_MODULE_V2_SIZE,
    .capabilities = RTL_GAME_MODULE_CAP_IDENTITY | RTL_GAME_MODULE_CAP_EXECUTION,
    .identity = &kIdentity,
    .execution = &kExecution,
};

static const SnesDsGame kGame = {
    .title = "Street Fighter Alpha 2",
    .module = &kModule,
    .boot = Boot,
#ifdef SNESDS_HAS_LOADING_CALLBACKS
    .loading_begin = SfaLoadingBegin,
    .loading_rom = SfaLoadingRom,
    .loading_end = SfaLoadingEnd,
#endif
    // Raster IRQ enables the display after line 25 and blanks after 216.
    .crop_top = 25,
    .spc_live_ports = true,
    .external_rom = "fat:/sfa2.sfc",
    .external_rom_sha256 = "910a29f834199c63c22beddc749baba746da9922196a553255deade59f4fc127",
};

int main(int argc, char **argv)
{
    static char launch_path[kSnesDsLaunchPathCapacity];
    SnesDsGame game = kGame;
    if (argc > 0 && SnesDs_ResolveLaunchPath(argv[0], launch_path, sizeof launch_path))
        game.launch_path = launch_path;
    return SnesDs_Run(&game);
}

