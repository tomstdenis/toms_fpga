bios_rom.vh: bios/bios.bin
	make -C tools
	cd bios ; ../tools/mkromhex ; mv -vf bios_rom.vh .. ; cd ..

bios/bios.bin: bios/bios.s
	make -C bios

.PHONY: sim
sim: bios/bios.bin timmy65_soc_tb.v
	iverilog -I../ -o sim.vvp timmy65_soc_tb.v
	(vvp sim.vvp -fst > $@.log && touch $@) || cat $@.log

.PHONY: clean
clean:
	make -C apps clean
	make -C bios clean
	make -C tools clean
	rm -f *.fst *.vvp sim sim.log
