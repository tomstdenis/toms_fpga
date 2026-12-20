bios_rom.vh: bios/bios.bin
	make -C tools
	cd bios ; ../tools/mkromhex ; mv -vf bios_rom.vh .. ; cd ..

# todo IOU one BIOS
bios/bios.bin:
	make -C bios

.PHONY: sim
sim: timmy65_soc_tb.v
	iverilog -I../cpu65c02 -o sim.vvp $^
	(vvp sim.vvp -fst > $@.log && touch $@) || cat $@.log

.PHONY: clean
clean:
	make -C bios clean
	make -C tools clean
	rm -f *.fst *.vvp sim sim.log
