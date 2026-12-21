AR      := ar65
CA65    := ca65
CL65    := cl65

CPU     := 65c02
CPPFLAGS:= -I../inc
CFLAGS  := -t none --cpu $(CPU) -O $(CPPFLAGS)
ASFLAGS := -t none --cpu $(CPU) $(CPPFLAGS)

LIB     := timmy65.a
OBJS    := crt0.o console.o qpi.o qpi_trans.o

.PHONY: all clean

all: $(LIB)

$(LIB): $(OBJS) ../inc/*.h
	rm -f $@
	$(AR) a $@ $(OBJS)

%.o: %.c
	$(CL65) $(CFLAGS) -c $< -o $@

%.o: %.s
	$(CA65) $(ASFLAGS) $< -o $@

clean:
	rm -f *.a *.o
