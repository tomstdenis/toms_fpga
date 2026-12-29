test_tilemode_v2.pass: tilemode_v2.v tilemode_v2_tb.v
	iverilog -I../ -o sim.vvp tilemode_v2_tb.v
	(vvp sim.vvp -fst > $@.log && touch $@) || cat $@.log

test_tilemode.pass: tilemode.v tilemode_tb.v
	iverilog -I../ -o sim.vvp tilemode_tb.v
	(vvp sim.vvp -fst > $@.log && touch $@) || cat $@.log

fontrom.vh: fontgen
	./fontgen > fontrom.vh

fontgen:
	gcc fontgen.c -o fontgen

clean:
	rm -f fontgen *.pass *.log *.ppm *.vvp
