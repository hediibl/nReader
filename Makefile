.SUFFIXES:
ifeq ($(strip $(DEVKITPPC)),)
$(error Please set DEVKITPPC in your environment. export DEVKITPPC=<path to>devkitPPC)
endif

include $(DEVKITPPC)/wii_rules

TARGET   := boot
BUILD    := build
PYTHON   ?= python3
GENERATE := $(PYTHON) tools/generate.py

export LD := $(CC)

CFLAGS   := -g -O2 -Wall $(MACHDEP) -Isource -I$(BUILD)/generated -I$(LIBOGC_INC)
LDFLAGS  := -g $(MACHDEP) -Wl,-Map,$(BUILD)/$(TARGET).map
LIBPATHS := -L$(LIBOGC_LIB)
LIBS     := -lfat -logc -lm

SOURCES  := $(sort $(shell find source -name '*.c'))
READINGS := $(patsubst source/%.c,%,$(filter source/nreader.c source/wii/%,$(SOURCES)))

GENERATED := $(READINGS:%=$(BUILD)/generated/%.c) $(BUILD)/generated/readings.c
OBJECTS   := $(SOURCES:%.c=$(BUILD)/%.o) $(GENERATED:%.c=%.o)

PROBES    := $(READINGS:%=$(BUILD)/probe/%.o)

.PHONY: all clean run FORCE
.SECONDARY:

all: $(TARGET).dol schema.json

schema.json: FORCE $(PROBES) tools/generate.py
	$(SILENTCMD)$(GENERATE) schema $@ $(BUILD)/probe $(PREFIX)readelf $(READINGS)

$(BUILD)/generated/schema.h: schema.json tools/generate.py
	@mkdir -p $(@D)
	$(SILENTCMD)$(GENERATE) hash $@ $<

$(BUILD)/source/nreader.o: $(BUILD)/generated/schema.h

$(TARGET).elf: $(OBJECTS)

$(BUILD)/source/%.o: source/%.c
	$(SILENTMSG) $<
	@mkdir -p $(@D)
	$(SILENTCMD)$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

$(BUILD)/generated/%.o: $(BUILD)/generated/%.c
	@mkdir -p $(@D)
	$(SILENTCMD)$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

$(BUILD)/probe/%.c: source/%.h Makefile
	@mkdir -p $(@D)
	@printf '#include "$*.h"\n__typeof__($(*F)_read) *const probe_read = $(*F)_read;\n$(*F)_t probe_data;\n_Static_assert(_Generic($(*F)_read, void (*)($(*F)_t *): 1, s32 (*)($(*F)_t *): 1, default: 0), "$(*F)_read must be void or s32 $(*F)_read($(*F)_t *)");\n' > $@

$(BUILD)/probe/%.o: $(BUILD)/probe/%.c
	$(SILENTCMD)$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

$(BUILD)/generated/%.c: $(BUILD)/probe/%.o tools/generate.py
	$(SILENTMSG) generating $*
	@mkdir -p $(@D)
	$(SILENTCMD)$(GENERATE) reading $* $< $(PREFIX)readelf $@

$(BUILD)/generated/readings.c: FORCE tools/generate.py
	@mkdir -p $(@D)
	$(SILENTCMD)$(GENERATE) index $@ $(READINGS)

clean:
	@echo clean ...
	@rm -rf $(BUILD) $(TARGET).elf $(TARGET).dol schema.json

run: $(TARGET).dol
	wiiload $<

-include $(OBJECTS:.o=.d) $(READINGS:%=$(BUILD)/probe/%.d)
