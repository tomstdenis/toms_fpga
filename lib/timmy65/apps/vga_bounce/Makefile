TARGET  := vga_bounce
LOAD    := 0x0300

CL65    := cl65
CA65    := ca65
CPU     := 65c02

CFG     := ../timmy65.cfg
INC     := ../inc
LIB     := ../lib/timmy65.a

CFLAGS  := -t none --cpu $(CPU) -Oirs -I$(INC)
ASFLAGS := -t none --cpu $(CPU) -I$(INC)
LDFLAGS := -t none --cpu $(CPU) -C $(CFG) -m $(TARGET).map

OBJS    := isr.o main.o

.PHONY: all woz clean

all: $(TARGET).bin

$(LIB):
	$(MAKE) -C ../lib

$(TARGET).bin: $(OBJS) $(LIB) $(CFG)
	$(CL65) $(LDFLAGS) -o $@ $(OBJS) $(LIB)

%.o: %.c
	$(CL65) $(CFLAGS) -c $< -o $@

%.o: %.s
	$(CA65) $(ASFLAGS) $< -o $@

woz: $(TARGET).bin
	@python3 -c 'import sys; d=open(sys.argv[1],"rb").read(); a=int(sys.argv[2],0); \
		[print(f"{a+i:04X}: " + " ".join(f"{b:02X}" for b in d[i:i+16])) for i in range(0,len(d),16)]; \
		print(f"{a:04X}R")' $(TARGET).bin $(LOAD) > $(TARGET).woz

clean:
	rm -f $(OBJS) $(TARGET).bin $(TARGET).map $(TARGET).woz