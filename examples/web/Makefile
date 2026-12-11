# Builds tclsh for the web playground, with Emscripten's emcc.
#
#   make
#   python3 -m http.server
#
# Then open http://localhost:8000.

EMCC ?= emcc

tclsh.mjs: ../../bin/tclsh.c ../../MicroTCL.h
	$(EMCC) ../../bin/tclsh.c -O2 -o tclsh.mjs \
		-sMODULARIZE -sEXPORT_ES6 -sEXPORT_NAME=createTclsh \
		-sINVOKE_RUN=0 -sEXIT_RUNTIME -sALLOW_MEMORY_GROWTH -sSTACK_SIZE=1MB \
		-sENVIRONMENT=worker -sEXPORTED_RUNTIME_METHODS=callMain,FS \
		-sEXPORTED_FUNCTIONS=_main,_TCL_GetVersion

clean:
	rm -f tclsh.mjs tclsh.wasm

.PHONY: clean
