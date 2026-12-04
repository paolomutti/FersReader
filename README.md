# FersReader

C++17 reader for raw `.frd` files saved by a **CAEN DT5215** concentrator in
raw mode, reading out **FERS A5202** boards (one board per optical link, 4
boards = one 2x2 SiPM panel). The raw-format reader is extracted from
[paolomutti/ReadFersRaw](https://github.com/paolomutti/ReadFersRaw)
(`src/fers_format.h`, `src/raw_reader.*`, `src/event_decoder.*`,
`src/hitmap.*`, `src/panel_map.*`, `src/palette.*`). No FERSlib dependency —
only the on-disk byte layout.

For every input file the program:

- decodes every event and accumulates **every hit** on a **16x16 panel hit
  map** (2x2 arrangement of the four 8x8 SiPM matrices, link `i` = matrix `i`,
  Hamamatsu channel-to-pixel map) plus a per-board `link x channel` hit map;
- writes gnuplot-readable data (`data/hitmap_panel.dat`,
  `data/hitmap_panel_xyz.dat`, `data/hitmap.dat`, ...) and gnuplot scripts
  (`data/plot/*.plt`), and **renders the plots with gnuplot** (pngcairo) when
  gnuplot is installed;
- prints to the terminal the **total number of events** and the **events per
  A5202** (per optical link).

## Build

```sh
make            # builds bin/fersreader (objects in obj/)
make testdata   # writes a synthetic data/sample_timing.frd
make test       # end-to-end test on the synthetic file
```

## Usage

```sh
# one or more raw files
./bin/fersreader --input data/run1.frd --input data/run2.frd

# every .frd file in a directory
./bin/fersreader --input-dir data --ext .frd

# options
./bin/fersreader --input run.frd --mode timing --out data --plot-dir data/plot --no-gnuplot
```

Options (see `--help`): `--input FILE` (repeatable), `--input-dir DIR`,
`--ext .frd`, `--mode auto|timing|spectroscopy-timing` (default `auto` decodes
every data event), `--nlinks N`, `--nch N`, `--out DIR`, `--plot-dir DIR`,
`--no-gnuplot`, `--dump N` (hex-dump the first N raw events).

The terminal output also lists the **events per data qualifier (DQF)** — i.e.
the acquisition mode actually present in the file — and warns when data
events were skipped by `--mode` or when no data event could be decoded
(use `--dump 5` to inspect the raw payload words in that case).

## Outputs

- terminal: total events, events per A5202 (link), events per DQF, total hits,
  crc errors
- `data/hitmap.dat` / `data/hitmap_xyz.dat` — per-board hit map (gnuplot `matrix`)
- `data/hitmap_panel.dat` / `data/hitmap_panel_xyz.dat` — **16x16 panel hit map**
- `data/hitmap_energy.dat`, `data/hitmap_panel_energy.dat` — charge maps
  (each pixel accumulates the HG ADC energy of its hits)
- `data/plot/hitmap.plt`, `data/plot/hitmap_panel.plt`,
  `data/plot/hitmap_energy.plt`, `data/plot/hitmap_panel_energy.plt` — gnuplot scripts
- `data/plot/*.png` — rendered by gnuplot (pngcairo, inferno-like palette); if
  gnuplot is not installed only the `.plt`/`.dat` files are written and can be
  rendered later with `gnuplot data/plot/hitmap_panel.plt`

Note on spectroscopy(-timing) files: with zero suppression off the channel
mask is all-ones in every event (one small energy per channel), so the hit
map counts only the channels in the trailing timing list (the real fired
channels); the full per-channel charge is accumulated separately in the
`*_energy` maps. In timing mode every hit word counts as one hit.

## Detector simulation tool (response map for MLE)

`make responsemap` builds `bin/make_response_map` (sources in `tools/`:
`make_response_map.cpp` + `sim_optics.*`, `sim_fers.*`, `sim_rng.*`, ported
from [paolomutti/SiPMSimulation](https://github.com/paolomutti/SiPMSimulation)
and extended to the full 2x2 panel: one GS20 scintillator over four 8x8
Hamamatsu matrices with neutron-capture photon transport, SiPM and FERS
A5202 response). It simulates the detector response and writes a response
map file:

```sh
./bin/make_response_map --out data/response_map.dat --nx 96 --ny 96 --nz 8 --photons 1000
```

The file is then used by the reconstruction as an alternative to the COG:

```sh
./bin/fersreader --input run.frd --method mle --response data/response_map.dat --pixel-mm 3.2125
```

`--response` also accepts `gaussian[:SIGMA_MM]` (built-in Gaussian PSF, no
file needed). `--method cog` (default) uses only the center of gravity.
With MLE, `clusters.dat` has two extra columns (`mle_x_mm mle_y_mm`, -1 when
no response node is sensitive) and the reco/virtual maps use the ML
position. When using a full-panel map, set `--pixel-mm` to the map's panel
extent / 16 (the tool prints the hint, e.g. 3.2125 mm for a 51.4 mm plane).

## Position reconstruction

With `--reco` (on by default) every hit gets an absolute time
`t = tstamp*8 ns + ToA*0.5 ns` (the DT5215 starts all boards on the same
clock, so this is one global time axis across links). Hits are sorted in
time and grouped into clusters of consecutive hits with gap
`--cluster-window` ns (default 100). Each time cluster is split into
connected components of neighboring panel pixels (8-connectivity), so
non-neighbor hit pixels end up in different clusters. Components with
fewer than `--min-cluster-size` hits (default 1) are discarded; components
with more than `--max-cluster-size` hits (default 64) are split into
consecutive-in-time chunks. The center of gravity of each surviving cluster
uses weight = ToT in timing mode, ADC amplitude (HG) in
spectroscopy(-timing) mode. Outputs: `data/clusters.dat`
(`t_ns x_mm y_mm weight nhits`), `data/hitmap_panel_reco.dat` (one count
per cluster on the 16x16 panel) and `data/hitmap_panel_virt.dat` — the
virtual-pixel map, one count per cluster at its COG, with virtual pixel
size `--virtual-mm` mm (default 0.3, i.e. a 160x160 map at 3 mm pitch) —
plus the gnuplot `.plt`/PNG for both.

## Raw format

A raw file is the verbatim DT5215 data stream, little-endian 32-bit words, as
a sequence of blocks (one per optical link):

```
word0 = 0xFFFFFFFF, word1 = 0xFFFFFFFF, word2 = (nrows<<8) | link
table : nrows rows x 8 words (event descriptor: size, pointer into the data
        area, 56-bit timestamp, 56-bit trigger id, 56-bit packet id, node,
        data qualifier, crc flag)
data  : event payloads back-to-back (filler words may sit between events)
```

Event payloads are decoded by their data qualifier (DTQ): `0x02` timing
(ToA+ToT per hit), `0x03`/`0x13` spectroscopy-timing (ADC + ToA + ToT),
`0x01` spectroscopy; service/start/counting/waveform/test events are skipped.
See `src/fers_format.h` for the full bit layout.

## Layout

```
Makefile
src/            reader + analysis sources (fers_format, raw_reader,
                event_decoder, hitmap, panel_map, palette, gnuplot_out,
                analyzer, options, main)
tools/          make_test_data.cpp (synthetic .frd generator)
data/           raw input files (.frd) + generated .dat outputs
data/plot/      gnuplot .plt scripts and .png plots
obj/            object files
bin/            executables (fersreader, make_test_data)
```
