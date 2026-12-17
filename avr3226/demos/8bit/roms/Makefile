.PHONY: apple2_hello.h
apple2_hello.h:
	xxd -i apple2_hello.bin > apple2_hello.h
	../../cc65/bin/cl65 --cpu 65c02 -Os --target none -Wl --start-addr,0x1000 -l apple2_hello.lst -m apple2_hello.map -vm apple2_demo.s -o apple2_hello.bin
	../../cc65/bin/cl65 --cpu 65c02 -Os --target none -Wl --start-addr,0x800 -l apple2_hello.lst -m apple2_hello.map -vm apple2_demo.s -o apple2_hello.dsk.bin
	truncate --size 143360 apple2_hello.dsk.bin
	../../cc65/bin/cl65 --cpu 65c02 -Os --target none -Wl --start-addr,0x800 -l lrg_boot.lst -m lrg_boot.map -vm lrg_boot.s -o lrg_boot.dsk.bin
	truncate --size 143360 lrg_boot.dsk.bin
	../../cc65/bin/da65 --start-addr 0x1000 apple2_hello.bin > apple2_hello.bin.asm
	
.PHONY: clean
clean:
	rm -f *.map *.lst apple2_hello.bin apple2_hello.bin.asm apple2_hello.dsk.bin lrg_boot.dsk.bin
