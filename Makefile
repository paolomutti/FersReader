CXX      ?= g++
CXXFLAGS ?= -O2 -std=c++17 -Wall -Wextra
BIN      := bin
OBJ      := obj

SRC := $(filter-out tools/%,$(wildcard src/*.cpp))
OBJFILES := $(patsubst src/%.cpp,$(OBJ)/%.o,$(SRC))
HDR := $(wildcard src/*.h)

.PHONY: all testdata test clean

all: $(BIN)/fersreader

$(BIN)/fersreader: $(OBJFILES) | $(BIN)
	$(CXX) $(CXXFLAGS) -o $@ $(OBJFILES)

$(OBJ)/%.o: src/%.cpp $(HDR) | $(OBJ)
	$(CXX) $(CXXFLAGS) -c -o $@ $<

$(BIN) $(OBJ):
	mkdir -p $@

# synthetic raw file in data/ (format reference + end-to-end test)
$(BIN)/make_test_data: tools/make_test_data.cpp | $(BIN)
	$(CXX) $(CXXFLAGS) -o $@ $<

testdata: $(BIN)/make_test_data
	./$(BIN)/make_test_data

# end-to-end test on the synthetic file
test: all testdata
	./$(BIN)/fersreader --input data/sample_timing.frd --no-gnuplot
	@awk 'NR>1{for(i=1;i<=NF;i++)s+=$$i}END{print s+0}' data/hitmap_panel.dat > /tmp/panel_total.txt; \
	  t=$$(cat /tmp/panel_total.txt); \
	  echo "panel hit map total = $$t (expect > 0)"; \
	  awk -v t=$$t 'BEGIN{exit !(t>0)}' || { echo "FAIL: panel hit map empty"; exit 1; }
	@n=$$(wc -l < data/hitmap_panel.dat); \
	  echo "panel dat lines = $$n (expect 17 = 1 comment + 16 rows)"; \
	  awk -v n=$$n 'BEGIN{exit !(n==17)}' || { echo "FAIL: panel dat size"; exit 1; }
	@test -f data/plot/hitmap_panel.plt || { echo "FAIL: no hitmap_panel.plt"; exit 1; }
	@test -f data/plot/hitmap.plt || { echo "FAIL: no hitmap.plt"; exit 1; }
	@echo "ALL TESTS PASSED"

clean:
	rm -rf $(BIN) $(OBJ)
	rm -f data/*.frd data/*.dat data/plot/*.plt data/plot/*.png
