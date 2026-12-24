# From the repository root with RACK_DIR set, build the test-only Windows host:
# make -f Makefile -f audio/tests/score_rack.mk score-rack
# Then run audio/tests/score_rack.ps1 from PowerShell.
ifdef ARCH_WIN
SCORE_PROBE ?= audio/build/score-rack.dll
.PHONY: score-rack
score-rack: build/src/plugin.cpp.o package-assets
	$(CXX) $(CXXFLAGS) -O1 -g0 -DSC_COMBINED -fno-finite-math-only -c audio/tests/score_rack.cpp -o audio/build/score-rack.o
	sed 's|^audio/build/src/score/plugin.cpp.o|audio/build/score-rack.o|' audio/build/component.rsp > audio/build/score-rack.rsp
	$(CXX) -Wl,--strip-debug -o $(SCORE_PROBE) $< $(subst @audio/build/component.rsp,@audio/build/score-rack.rsp,$(LDFLAGS))
endif
