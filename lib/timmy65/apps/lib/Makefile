AR      := ar65
CA65    := ca65
CL65    := cl65

CPU     := 65c02
CPPFLAGS:= -I../inc
CFLAGS  := -t none --cpu $(CPU) -O $(CPPFLAGS)
ASFLAGS := -t none --cpu $(CPU) $(CPPFLAGS)

LIB     := timmy65.a
OBJS    := crt0.o console.o

.PHONY: all clean

all: $(LIB)

$(LIB): $(OBJS)
	rm -f $@
	$(AR) a $@ $(OBJS)

crt0.o: crt0.s
	$(CA65) $(ASFLAGS) $< -o $@

console.o: console.c
	$(CL65) $(CFLAGS) -c $< -o $@

clean:
	rm -f *.a *.o