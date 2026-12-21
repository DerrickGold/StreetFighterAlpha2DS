CC := arm-none-eabi-gcc
CXX := arm-none-eabi-g++
AR := arm-none-eabi-gcc-ar
RT := $(SNESDS_RUNTIME)
OUT := build/core
GEN := chip/cache.c chip/sdd1.c chip/pack.c chip/poses.c $(wildcard build/gen/*.c)
RTSRCS  := $(shell cat $(SNESDS_ROOT)/runtime-sources.txt)
OBJS    := $(addprefix $(OUT)/,$(GEN:.c=.o)) \
           $(addprefix $(OUT)/rt/,$(patsubst %.cpp,%.o,$(RTSRCS:.c=.o)))

INCS := -I$(BLOCKSDS)/libs/libnds/include -Iport -Ibuild -Ibuild/gen -I$(RT)/include -I$(RT)/src -I$(RT)/src/core \
           -I$(RT)/src/snes -I$(RT)/src/support -I$(RT)/src/runner -I$(RT)/src/snes/accuracy/include \
           -I$(SNESDS_ROOT)/include
RUNTIME_CONFIG := $(SNESDS_ROOT)/include/snesds_runtime_config.h
CORE_MAKEFILE := $(firstword $(MAKEFILE_LIST))

DEFS := $(SNESDS_RUNTIME_DEFS) -DSNESRECOMP_FAST_BUS=2
CFLAGS  = $(ISA) -mcpu=arm946e-s+nofp -specs=$(BLOCKSDS)/sys/crts/ds_arm9.specs $(OPT) -std=gnu11 \
           -ffunction-sections -fdata-sections -MMD -MP -w -Wno-error=incompatible-pointer-types $(INCS) $(DEFS)
CXXFLAGS = $(subst -std=gnu11,-std=gnu++20,$(CFLAGS)) -fno-exceptions -fno-rtti


OPT := -O2
ISA := -marm
$(OUT)/chip/sdd1.o: OPT := -O3
$(OUT)/build/gen/%.o: OPT := -Os
$(OUT)/build/gen/%.o: ISA := -mthumb
.DEFAULT_GOAL := $(OUT)/libcore.a

$(OUT)/libcore.a: $(OBJS)
	@rm -f $@ && $(AR) rcs $@ $^ && echo "AR $@ ($(words $^) objects)"

$(OUT)/rt/%.o: $(RT)/%.cpp $(RUNTIME_CONFIG) $(CORE_MAKEFILE)
	@mkdir -p $(dir $@)
	@$(CXX) $(CXXFLAGS) -c $< -o $@ 2> $@.err || { cat $@.err >&2; exit 1; }
$(OUT)/rt/%.o: $(RT)/%.c $(RUNTIME_CONFIG) $(CORE_MAKEFILE)
	@mkdir -p $(dir $@)
	@$(CC) $(CFLAGS) -c $< -o $@ 2> $@.err || { cat $@.err >&2; exit 1; }
$(OUT)/%.o: %.c $(RUNTIME_CONFIG) $(CORE_MAKEFILE)
	@mkdir -p $(dir $@)
	@$(CC) $(CFLAGS) -c $< -o $@ 2> $@.err || { cat $@.err >&2; exit 1; }

-include $(OBJS:.o=.d)

