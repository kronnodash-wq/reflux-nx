ifeq ($(strip $(DEVKITPRO)),)
$(error "Please set DEVKITPRO in your environment.")
endif

include $(DEVKITPRO)/libnx/switch_rules

TARGET      := reflux_nx
SOURCES     := source
APP_TITLE   := Reflux NX
APP_AUTHOR  := Homebrew
APP_VERSION := 0.2.0

ARCH     := -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE
CFLAGS   := -g -Wall -O2 -ffunction-sections $(ARCH) -D__SWITCH__
CXXFLAGS := $(CFLAGS) -fno-rtti -fno-exceptions -std=gnu++17
LDFLAGS  := -specs=$(DEVKITPRO)/libnx/switch.specs -g $(ARCH) -Wl,-Map,$(notdir $*.map)

LIBDIRS  := $(PORTLIBS) $(LIBNX)
LIBS     := -lSDL2_image -lSDL2_mixer -lSDL2_ttf -lSDL2 -lfreetype -lharfbuzz -lfreetype -lpng -ljpeg -lbz2 -lz -lEGL -lGLESv2 -lglapi -ldrm_nouveau -lnx -lm

CFILES   := $(foreach dir,$(SOURCES),$(wildcard $(dir)/*.c))
CPPFILES := $(foreach dir,$(SOURCES),$(wildcard $(dir)/*.cpp))
OFILES   := $(CPPFILES:.cpp=.o) $(CFILES:.c=.o)

all: $(TARGET).nro

$(TARGET).elf: $(OFILES)
	$(CXX) $(OFILES) $(LDFLAGS) $(foreach dir,$(LIBDIRS),-L$(dir)/lib) $(LIBS) -o $@

$(TARGET).nro: $(TARGET).elf
	elf2nro $< $@

%.o: %.cpp
	$(CXX) $(CXXFLAGS) $(foreach dir,$(LIBDIRS),-I$(dir)/include) -c $< -o $@

clean:
	rm -f $(OFILES) $(TARGET).elf $(TARGET).nro
