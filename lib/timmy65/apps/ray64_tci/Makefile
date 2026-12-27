TARGET  := app
LOAD    := 0x0300

CL65    := cl65
CA65    := ca65
CPU     := 65c02
CFG     := ../timmy65.cfg

CFLAGS  := -t none --cpu $(CPU) -Oirs -I../inc/
ASFLAGS := -t none --cpu $(CPU)
LDFLAGS := -t none --cpu $(CPU) -C $(CFG) -m $(TARGET).map

OBJS    := main.o mulscale.o ../lib/timmy65.a

.PHONY: all woz clean

../lib/timmy65.a:
	make -C ../lib

all: $(TARGET).bin

$(TARGET).bin: $(OBJS) $(CFG)
	$(CL65) $(LDFLAGS) -o $@ $(OBJS)

%.o: %.c
	$(CL65) $(CFLAGS) -c $< -o $@

%.o: %.s
	$(CA65) $(ASFLAGS) $< -o $@

woz: $(TARGET).bin
	@python3 -c 'import sys; d=open(sys.argv[1],"rb").read(); a=int(sys.argv[2],0); \
		[print(f"{a+i:04X}: " + " ".join(f"{b:02X}" for b in d[i:i+16])) for i in range(0,len(d),16)]; \
		print(f"{a:04X}R")' $(TARGET).bin $(LOAD) > $(TARGET).woz
	@echo "Wrote $(TARGET).woz ($$(wc -c < $(TARGET).bin) bytes)"

clean:
	rm -f $(OBJS) $(TARGET).bin $(TARGET).map $(TARGET).woz
