loader: loader.c ../network.h
	gcc -O0 -g3 loader.c -o loader

.PHONY: demo
demo: loader
	./loader /dev/ttyUSB1 0x01 write_frame test0.rgb 0
	./loader /dev/ttyUSB1 0x01 write_frame test1.rgb 1
	./loader /dev/ttyUSB1 0x01 write_frame test2.rgb 2
	./loader /dev/ttyUSB1 0x01 write_frame test3.rgb 3
	./loader /dev/ttyUSB1 0x01 write_sequence test.seq
	./loader /dev/ttyUSB1 0x01 reset

.PHONY: clean
clean:
	rm -f loader
