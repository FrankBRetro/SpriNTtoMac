# Marshal, for SpriNTtoMac. It is a SpIDE project: spcc and spasm come from the spasm project beside this repository.
SPASM  ?= ../../../spasm
BIN     = $(abspath $(SPASM))/bin
LIB     = $(abspath $(SPASM))/lib
DRIVE   = ../../drive

marshal.prg: MARSHAL.C MARSHAL.PRJ MAIN.FRM
	@$(MAKE) -s -C $(SPASM) tools library
	@mkdir -p build
	@cp MARSHAL.C MARSHAL.PRJ MAIN.FRM build/
	cd build && $(BIN)/spform "-L$(LIB)" -with=themes,looks,glass MARSHAL.PRJ
	cd build && $(BIN)/spcc -m68030 @BUILD.RSP
	$(BIN)/spasm -quiet -nosym -DSTACK=32768 -Ftos -tos-flags=7 -o $@ build/BUILD.S

install: marshal.prg
	mkdir -p $(DRIVE)/APPS/MARSHAL/SRC
	cp marshal.prg $(DRIVE)/APPS/MARSHAL/MARSHAL.PRG
	cp MARSHAL.C MARSHAL.PRJ MAIN.FRM $(DRIVE)/APPS/MARSHAL/SRC/

clean:
	rm -rf build marshal.prg

.PHONY: install clean
