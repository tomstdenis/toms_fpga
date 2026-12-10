# 8-Bit 8-Bit Emulator Project

This project is to put an 8-bit computer emulator on an AVR Tiny-2 3226 based system I made using my custom PCB for the 3226.  Why?  Because I wanted to.  Anyways, the code is meant to be somewhat modular to support a variety of 8-bit like computers (and a basic RISC-V because I'm mad with power).  The overall configuration is split into two build targets the PC and AVR.

On the PC I use ncurses to do keyboard/display out.  On the AVR side right now the Apple 2 display is done via VT100 commands sent out the low voltage (lvtx) Serial1 output.  Eventually I want to also support a SPI snooper which mirrors the SRAM and renders the video out automagically.

## Building

### PC Targets

On the PC you can build using the pcdemo.pc host:

```
    make clean && CFLAGS="-DBOARD_APPLE2" make
```

Which builds the Apple 2 demo using whatever ROM file was configured in pcdemo.pc.  To build for the RISC-V target:

```
    make clean && CFLAGS="-DBOARD_RISCV" make
    cd riscv
    bash build.sh
```

The ``build.sh`` script builds the flash image that is needed hosting the demo application.

### AVR Target

To build for the AVR target use the ``avrapp`` and ``avrupload`` make targets.  This requires Arduino IDE, Arduino CLI, and the megaTinyCore packages to be installed.  It builds for a Tiny-2 3226 using a 20MHz external clock.  The ``PORT`` variable in the makefile should be changed to your UPDI programmer.

The AVR is configured as per my PCB I designed but briefly.

- 20MHz external clock
- PC3 is the CS for the EEPROM (min 1Mbit)
- PA4 is the CS for the SRAM (min 1Mbit)
- SPI is used in the alternative position
- Serial1 is configured for 230400 baud 8N1, TX only
- Serial0 is configured for 230400 baud 8N1, bidirecional

To build and upload:

```
    make avrapp avrupload
```

Which if all goes to plan should build the emulator and upload it to the AVR.

## Configuring the Emulator (AVR)

Using Arduino as the build platform simplifies some things but makes development a bit of a pain.  To work within the Arduino build system the emulator is actually a mess of everything included into one compliation unit (using #ifdef guards).  The common configuration setting are in ``00_top.h`` which controls things like the cache configuration.  For the target you intend to emulate the configuration is set in ``8bit.ino``.

In the default configuration ``BOARD_APPLE2`` is define at the top of ``8bit.ino`` which enables Apple 2 board emulation.  The ``BOARD_APPLE1`` configuration also works.

## Runtime

When the AVR emulation application starts it enters ``prog_mode`` waiting for commands such as read and write EEPROM, (eventually) read and write SRAM, (eventually) CPU debugging, and boot the board.

When ``prog_mode`` exits the default is to copy the first 64KB of EEPROM over the first 64KB of SRAM and then reset the CPU and re-init the cache.  

The EEPROM commands support reading and writing blocks of data to arbitrary locations.  Both work in (up to) 32 byte chunks.  The handshaking is a bit weak right now so there's timing you should follow.

To write to the EEPROM you send a 0xC0 byte followed by 4 bytes for the address, and 2 bytes for the length.  After that you send upto 32 bytes at a time where you wait 10ms after every block.  After
the last block you should expect a 0xC0 byte back from the AVR.

To read from the EEPROM you send a 0xC1 byte followed by the 4 bytes of address, and 2 bytes for the length.  After that the AVR transmits upto 32 byte at a time from the EEPROM.  After the last EEPROM byte expect a 0xC1 back from the AVR.

To exit ``prog_mode`` send an ESC byte (0x1B).  To enter ``prog_mode`` at runtime send an 0x80 byte.

### Loading the ROMs

Using the loader tool from ``tools/loader.c`` you can upload a ROM file using the ``upload`` command.

```
    tools/loader /dev/ttyUSB3 upload 0xC000 roms/apple_iie_c000_ffff.bin
```

That will upload the Apple iie ROM starting at 0xC000 to the ROM.

### Resetting the Board

You can also using the loader program to reset the board.

```
    tools/loader /dev/ttyUSB3 reset
```

This will transmit the bytes 0x80 0x1B which forces the AVR to enter ``prog_mode`` and then exit again effectively cold booting the computer.

## Using the Emulator

![Applesoft basic running on my AVR displayed via my VT100 emulator](apple2_basic.png)

In my setup (currently) I'm feeding the lvTX pin of my AVR 3226 PCB to my Tang Nano1K (on my carrier board) running my vga_demo (vt100).  The emulator renders that Apple2 40 column/LRG display using VT100/ANSI escape codes (and logic to avoid redundant writes).  It makes use of some custom ANSI codes I added to enable X and Y doubling to give a 40x25 display.

To construct this setup you'll need to build three of my boards:

- The **Tang Nano1K carrier board**.  This is used to break out a Tang Nano1K FPGA board into three distinct dual-PMOD headers.  Of which pin41 is used for the lvTX output from the AVR and PMOD2 is used with my VGA adpater.
- The **RGB222 VGA Adapter**.  This board uses a single PMOD to output a VGA signal (via '541 buffer) in 64-color VGA output.
- The **AVR Tiny-2 '3226 board'** fully populated with SPI SRAM (PA4), SPI EEPROM (PC3), the CH340C + USB header, the 20 MHz XTAL OSC, and the three lvTX voltage divider resistors.
- (optional) The **AVR UPDI Programmer** I designed which uses a CH340C and a resistor to make a UPDI programmer.  If you already have one just wire it up to the labelled pins on the 3226 board to upload the firmware.

```
    ┌─────────────────────────────────┐                             
    │ Carrier Board         ┌────────┐│       ┌────────────────────┐
    │   ┌─────────┐         │ PMOD0  ││◄──────┤(lvTX to pin 41)    │
    │   │         │         │        ││       │ AVR Tiny-2 3226    │
    │   │ Tang    │         └────────┘│       │             Board  │
    │   │ Nano1k  │                   │       └────────────────────┘
    │   │ FPGA    │         ┌────────┐│                             
    │   │         │         │ PMOD1  ││                             
    │   │         │         │        ││                             
    │   │         │         └────────┘│                             
    │   │         │                   │                             
    │   │         │         ┌────────┐│       ┌────────────────────┐
    │   │         │         │ PMOD2  ││       │                    │
    │   └─────────┘         │        │├──────►│ VGA RGB222 Adapter │
    │                       └────────┘│       │                    │
    └─────────────────────────────────┘       └────────────────────┘
```

The easiest way to interface with it for now is with a terminal program like ``tio``.  I've got backspace and ^H support, ^C and ^B work as well.

While using the VT100 as the display 80 column and HRG modes are **not supported**.  They will run in the emulated platform but the output will be corrupted.  Banked memory is not supported either so anything that relies on that will fail.  The plan to support higher resolution video modes is to use an FPGA in SPI snooping mode to basically use SRAM transactions as signals for what to draw to the VGA.

### RISC-V

As of this writing I haven't fully ported my RISC-V board emulator to the AVR side.  Most notably I need to get the ``prog_mode`` support >64KB write jobs and I need to write the AVR side of the kbd/display drivers.  I suspect the CPU core will work just fine 

### Performance

The emulator currently runs at about 1/10th the speed of a 1MHz 6502.  I mean we're running this on an tiny 8-bit CPU which has to use an indirect cache since it can't address the entire RAM range.  The project wasn't to make a real-time emulator so that's fine with me :)

Applesoft basic tends to eat keyboard input when busy.  I don't know if that's a bug in my keyboard driver or just how the 6502 software works.  Eitherway if you're typing code into basic wait for the prompt line before starting the next line you're typing.  This goes doubly on lines that have syntax errors which seem to take a lot longer to work through.

When the benchmarking ``BENCHMARK`` and cache stats ``CACHE_STATS`` are enabled the AVR code will print out statistics about once per second.  For example:

```
    Elapsed: 1001 ms, Cpu cycles: 113116, Cpu micros: 978840, display micros: 9572, Cache Hit: 63120, Cache Miss: 971
    Elapsed: 1002 ms, Cpu cycles: 112829, Cpu micros: 979800, display micros: 9517, Cache Hit: 62884, Cache Miss: 971
    Elapsed: 1001 ms, Cpu cycles: 113583, Cpu micros: 979450, display micros: 8362, Cache Hit: 63227, Cache Miss: 948
    Elapsed: 1002 ms, Cpu cycles: 114184, Cpu micros: 979883, display micros: 8402, Cache Hit: 63673, Cache Miss: 942
    Elapsed: 1001 ms, Cpu cycles: 113369, Cpu micros: 979746, display micros: 8408, Cache Hit: 62894, Cache Miss: 970
    Elapsed: 1001 ms, Cpu cycles: 113093, Cpu micros: 978924, display micros: 9402, Cache Hit: 63215, Cache Miss: 962
```

Each line represents about 1 seconds worth of data. It outputs the following data:

- **Cpu cycles**:  Represents a nominal count of CPU cycles. Note this isn't necessarily the number of instructions.  For the 6502 for instance I try to count CPU cycles in terms of how many clock cycles a real 6502 would used.  Which means "113116" cpu cycles per second represents a 6502 running at approximately 113KHz.
- **Cpu micros**: Represents how many microseconds were spent on the CPU emulation during this period.  In the above example, about 970ms of every 1000ms is spent on CPU emulation.
- **display micros**: Repesents how many microseconds were spent on Display emulation.  In the above example, about 9.5ms per 1000ms is spent on formatting the display into VT100 commands.
- **Cache Hit**: The number of hits to the internal cache.  (note: on the 6502 targets the zero page is permanently mapped into internal SRAM)
- **Cache Miss**: The number of misses resulting in cache lines being filled.

Note that CPU instructions take varying amounts of actual AVR time to emulate so even with 100% cache hits the **Cpu cycles** count can vary depending on what is being executed.

### Tuning

The cache size and line configuration can be tuned in ``00_top.h`` (look for ``CACHE_LINE_BITS``).  At most in any configuration you can have about 2KB of cache but to be safe you should limit it to 1.5KB or so.  Cache helps (avoids SPI SRAM fetches) quite a bit and you typically need at least 1KB to have any semblance of order.  2KB helps a lot in screen scrolling scenarios but again it cuts it close with the internal usage.

The display is also not a concurrent process, instead the display is refreshed from the video memory contents periodically.  Call this too often and the CPU will crawl, too infrequently and the output will be very laggy.  Search for ``TICKS_PER_FPS``.  On the Apple2 we also do a lot of dirty memory tracking so we don't call the display if the video memory hasn't been touched.  Even then in the cache controller we also track 40 column addressing (writes to the range $400..$FFF) so we only redraw lines that change, and then even then we keep a shadow buffer of the video memory where we only redraw cells that changed.

When the SPI snooping is available as an option this entire display call can be muted and instead flushing dirty video memory cache lines will be enough for the FPGA to render an "Apple 2 display."

## TODO's

There's a bunch of TODO's on this project:

- .dsk support:
    - Test out my SD hat.
    - Write tool to take 35x16x256 byte .dsk file and preformat it by turning each 256 byte sector into preformatted 512 byte sectors that includes the header data (sector address, data header, etc) as well
    as pre-nibble the data.  
    - Update ``prog_mode`` to support writing to the SD card
    - Add the emulation code to the PC side using the preformatted disk images
    - Add the AVR code
- SPI snooping:
    - Already made the PCB, need to assemble it and test
    - Write Verilog to snoop SPI into read/write command streams
    - Write Verilog to emulate an Apple lo/hi res display based on bus activity.
- Optimize the 6502 core
    - Right now I'm getting about 1/10th performance.  It'd be nice to get that a bit higher.
- Other peripheral support (paddles/etc)