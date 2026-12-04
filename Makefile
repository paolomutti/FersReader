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

# full-detector simulation tool (GS20 + neutron capture + SiPM + FERS A5202,
# ported from paolomutti/SiPMSimulation, extended to the 2x2 panel); writes a
# response map usable by --method mle --response
$(BIN)/make_response_map: tools/make_response_map.cpp tools/sim_optics.cpp tools/sim_fers.cpp tools/sim_rng.cpp src/panel_map.cpp src/hitmap.cpp | $(BIN)
	$(CXX) $(CXXFLAGS) -Isrc -o $@ $^

responsemap: $(BIN)/make_response_map
	./$(BIN)/make_response_map --out data/response_map.dat

testdata: $(BIN)/make_test_data
	./$(BIN)/make_test_data

# end-to-end test on the synthetic files (timing + spectroscopy-timing)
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
	@grep -q "set xrange \[-0.5:15.5\]" data/plot/hitmap_panel.plt || { echo "FAIL: panel xrange not 0-based 16 cells"; exit 1; }
	@grep -q "set yrange \[-0.5:15.5\]" data/plot/hitmap_panel.plt || { echo "FAIL: panel yrange not 0-based 16 cells"; exit 1; }
	@grep -q "'15' 15" data/plot/hitmap_panel.plt || { echo "FAIL: panel tick 15 missing"; exit 1; }
	@echo "--- reconstruction ---"
	@test -f data/clusters.dat || { echo "FAIL: no clusters.dat"; exit 1; }
	@s=$$(awk 'NR>1{s+=$$5}END{print s+0}' data/clusters.dat); \
	  echo "clusters.dat total nhits = $$s (expect 114 = all hits, min=1 max=64)"; \
	  awk -v s=$$s 'BEGIN{exit !(s==114)}' || { echo "FAIL: cluster nhits sum"; exit 1; }
	@n=$$(wc -l < data/hitmap_panel_virt.dat); \
	  echo "virt map lines = $$n (expect 161 = 1 comment + 160 rows at 0.3 mm)"; \
	  awk -v n=$$n 'BEGIN{exit !(n==161)}' || { echo "FAIL: virt map size"; exit 1; }
	@c=$$(awk 'NR>1{n++}END{print n+0}' data/clusters.dat); \
	  v=$$(awk 'NR>1{for(i=1;i<=NF;i++)s+=$$i}END{print s+0}' data/hitmap_panel_virt.dat); \
	  echo "virt map total $$v vs clusters $$c (must be equal)"; \
	  awk -v v=$$v -v c=$$c 'BEGIN{exit !(v==c && v>0)}' || { echo "FAIL: virt map total"; exit 1; }
	./$(BIN)/fersreader --input data/sample_timing.frd --no-gnuplot --max-cluster-size 1 > /tmp/max1.log
	@c=$$(awk 'NR>1{n++}END{print n+0}' data/clusters.dat); \
	  echo "max-cluster-size 1: clusters = $$c (expect 114, one per hit)"; \
	  awk -v c=$$c 'BEGIN{exit !(c==114)}' || { echo "FAIL: max-cluster-size split"; exit 1; }
	./$(BIN)/fersreader --input data/sample_timing.frd --no-gnuplot --min-cluster-size 3 > /tmp/min3.log
	@c=$$(awk 'NR>1{n++}END{print n+0}' data/clusters.dat); \
	  d=$$(grep "discarded_small" /tmp/min3.log | awk '{print $$2}'); \
	  echo "min-cluster-size 3: clusters = $$c, discarded = $$d"; \
	  awk -v c=$$c -v d=$$d 'BEGIN{exit !(c>0 && c<114 && d>0)}' || { echo "FAIL: min-cluster-size"; exit 1; }
	@echo "--- MLE with simulated response map ---"
	$(MAKE) --no-print-directory $(BIN)/make_response_map >/dev/null
	./$(BIN)/make_response_map --out data/test_response_full.dat --nx 8 --ny 8 --nz 2 --photons 200 --seed 7 2>/dev/null
	./$(BIN)/fersreader --input data/sample_timing.frd --no-gnuplot --method mle --response data/test_response_full.dat --pixel-mm 3.2125 > /tmp/mle.log
	@grep -q "response map:" /tmp/mle.log || { echo "FAIL: no response map load"; exit 1; }
	@n=$$(awk 'NR==2{print NF}' data/clusters.dat); \
	  echo "clusters.dat fields = $$n (expect 7 with mle columns)"; \
	  awk -v n=$$n 'BEGIN{exit !(n==7)}' || { echo "FAIL: clusters.dat columns"; exit 1; }
	@awk 'NR>1 && ($$6<0 || $$6>51.5 || $$7<0 || $$7>51.5){bad++} END{exit !(bad==0)}' data/clusters.dat \
	  || { echo "FAIL: mle position out of panel"; exit 1; }
	@c=$$(awk 'NR>1{n++}END{print n+0}' data/clusters.dat); \
	  v=$$(awk 'NR>1{for(i=1;i<=NF;i++)s+=$$i}END{print s+0}' data/hitmap_panel_virt.dat); \
	  echo "mle virt total $$v vs clusters $$c (must be equal)"; \
	  awk -v v=$$v -v c=$$c 'BEGIN{exit !(v==c && v>0)}' || { echo "FAIL: mle virt total"; exit 1; }
	@echo "--- spectroscopy-timing mode ---"
	./$(BIN)/fersreader --input data/sample_spectro_timing.frd --no-gnuplot > /tmp/tspect.log
	@grep -q "dqf 0x03 (spectroscopy-timing" /tmp/tspect.log || { echo "FAIL: no dqf 0x03 events"; exit 1; }
	@grep -q "dqf 0x13 (spectroscopy-timing" /tmp/tspect.log || { echo "FAIL: no dqf 0x13 events"; exit 1; }
	@awk 'NR>1{for(i=1;i<=NF;i++)s+=$$i}END{print s+0}' data/hitmap_panel.dat > /tmp/panel_total2.txt; \
	  t=$$(cat /tmp/panel_total2.txt); \
	  echo "spectro-timing panel hit map total = $$t (expect > 0)"; \
	  awk -v t=$$t 'BEGIN{exit !(t>0)}' || { echo "FAIL: spectro-timing panel empty"; exit 1; }
	@awk 'NR>1{for(i=1;i<=NF;i++)s+=$$i}END{print s+0}' data/hitmap_panel_energy.dat > /tmp/panel_en.txt; \
	  e=$$(cat /tmp/panel_en.txt); \
	  echo "spectro-timing panel charge map total = $$e (expect > 0)"; \
	  awk -v e=$$e 'BEGIN{exit !(e>0)}' || { echo "FAIL: spectro-timing charge map empty"; exit 1; }
	@test -f data/plot/hitmap_panel_energy.plt || { echo "FAIL: no hitmap_panel_energy.plt"; exit 1; }
	@echo "--- wrong --mode diagnostic ---"
	./$(BIN)/fersreader --input data/sample_spectro_timing.frd --mode timing --no-gnuplot > /tmp/wrongmode.log
	@grep -q "skipped by --mode timing" /tmp/wrongmode.log || { echo "FAIL: no skipped-by-mode note"; exit 1; }
	@grep -q "no data event decoded" /tmp/wrongmode.log || { echo "FAIL: no empty-decode warning"; exit 1; }
	@echo "--- --dump ---"
	./$(BIN)/fersreader --input data/sample_timing.frd --no-gnuplot --dump 1 > /tmp/dump.log
	@grep -q "dqf=0x2F (service)" /tmp/dump.log || { echo "FAIL: --dump output"; exit 1; }
	./$(BIN)/fersreader --input data/sample_timing.frd --no-gnuplot --dump 2 > /tmp/dump2.log
	@grep -q "dqf=0x02 (timing (ToA+ToT))" /tmp/dump2.log || { echo "FAIL: --dump timing event"; exit 1; }
	@echo "ALL TESTS PASSED"

clean:
	rm -rf $(BIN) $(OBJ)
	rm -f data/*.frd data/*.dat data/plot/*.plt data/plot/*.png
