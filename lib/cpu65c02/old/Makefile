all: test_65c02.pass 

test_65c02.pass: ../65c02_tb.v
	iverilog -I../../ -I../ -o sim.vvp $^
	(vvp sim.vvp -fst > $@.log && touch $@) || cat $@.log

.PHONY: clean
clean:
	rm -f sim.vvp *.log *.vcd *.pass
