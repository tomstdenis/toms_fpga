all: cpu65c02_x2_rom.vh test_65c02.pass test_65c02_x2.pass

cpu65c02_x2_rom.vh: table_gen.c
	gcc table_gen.c -o table_gen
	./table_gen
	rm -f table_gen

test_65c02.pass: 65c02_tb.v
	iverilog -I../ -o sim.vvp $^
	(vvp sim.vvp -fst > $@.log && touch $@) || cat $@.log

test_65c02_x2.pass: 65c02_tb.v cpu65c02_x2_rom.vh
	iverilog -D CPU65C02_DUALCLOCK -I../ -o sim.vvp 65c02_tb.v
	(vvp sim.vvp -fst > $@.log && touch $@) || cat $@.log

.PHONY: clean
clean:
	rm -f sim.vvp *.log *.vcd *.pass
