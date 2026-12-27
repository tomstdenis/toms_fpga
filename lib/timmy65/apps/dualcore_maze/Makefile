TARGET   := app
LOAD     := 0x0800

TARGET2  := main2
LOAD2    := 0x0200

CL65     := cl65
CA65     := ca65
CPU      := 65c02
CFG      := ../timmy65_core1.cfg
CFG2     := ../timmy65_core2.cfg

CFLAGS   := -t none --cpu $(CPU) -Oirs -I../inc/
ASFLAGS  := -t none --cpu $(CPU)
LDFLAGS  := -t none --cpu $(CPU) -C $(CFG)  -m $(TARGET).map
LDFLAGS2 := -t none --cpu $(CPU) -C $(CFG2) -m $(TARGET2).map

OBJS     := mulscale.o main.o ../lib/timmy65.a
OBJS2    := mulscale.o main2.o ../lib/crt0.o

.PHONY: all woz clean

../lib/timmy65.a ../lib/crt0.o:
	make -C ../lib

all: $(TARGET).bin $(TARGET2).bin

$(TARGET).bin: $(OBJS) $(CFG)
	$(CL65) $(LDFLAGS) -o $@ $(OBJS)

$(TARGET2).bin: $(OBJS2) $(CFG2)
	$(CL65) $(LDFLAGS2) -o $@ $(OBJS2)

%.o: %.c
	$(CL65) $(CFLAGS) -c $< -o $@

%.o: %.s
	$(CA65) $(ASFLAGS) $< -o $@

woz: $(TARGET).bin $(TARGET2).bin
	@python3 -c 'import sys; \
		dump = lambda fn, a: [print(f"{a+i:04X}: " + " ".join(f"{b:02X}" for b in d[i:i+16])) for d in [open(fn,"rb").read()] for i in range(0,len(d),16)]; \
		a1, a2 = int(sys.argv[2], 0), int(sys.argv[4], 0); \
		dump(sys.argv[3], a2 + 0x8000); \
		dump(sys.argv[1], a1); \
		print(f"{a1:04X}R")' $(TARGET).bin $(LOAD) $(TARGET2).bin $(LOAD2) > $(TARGET).woz
	@echo "Wrote $(TARGET).woz (core2: $$(wc -c < $(TARGET2).bin) bytes, core1: $$(wc -c < $(TARGET).bin) bytes)"

clean:
	rm -f main.o $(OBJS2) $(TARGET).bin $(TARGET).map $(TARGET2).bin $(TARGET2).map $(TARGET).woz
