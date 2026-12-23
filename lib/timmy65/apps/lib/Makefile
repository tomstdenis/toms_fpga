AR       := ar65
CA65     := ca65
CL65     := cl65

CPU      := 65c02
CPPFLAGS := -I../inc
CFLAGS   := -t none --cpu $(CPU) -Oirs $(CPPFLAGS)
ASFLAGS  := -t none --cpu $(CPU) $(CPPFLAGS)

SRCS_C   := $(wildcard *.c)
SRCS_S   := $(wildcard *.s)
OBJS     := $(patsubst %.c,%.o,$(SRCS_C)) $(patsubst %.s,%.o,$(SRCS_S))
DEPS     := $(OBJS:.o=.d)

LIB      := timmy65.a

.PHONY: all clean

all: $(LIB)

$(LIB): $(OBJS)
	rm -f $@
	$(AR) a $@ $(OBJS)

%.o: %.c
	$(CL65) $(CFLAGS) --create-dep $(@:.o=.d) -c $< -o $@

%.o: %.s
	$(CA65) $(ASFLAGS) --create-dep $(@:.o=.d) $< -o $@

-include $(DEPS)

clean:
	rm -f $(LIB) $(OBJS) $(DEPS)
