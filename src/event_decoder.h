#pragma once
#include <cstdint>
#include <vector>
#include "raw_reader.h"

// Acquisition mode requested by the user.
enum class AcqMode {
    Auto,          // accept timing + spectroscopy(-timing) events
    Timing,        // only DTQ_TIMING (ToA + ToT)
    SpectroTiming  // only DTQ_TSPECT / DTQ_SPECT (ToA + ToT + ADC amplitude)
};

// One decoded hit (one fired channel inside one event).
struct Hit {
    int      link = 0;
    int      node = 0;
    int      ch   = 0;          // channel 0..63 on the board
    uint32_t toa_lsb  = 0;      // ToA in LSB (0.5 ns)
    uint32_t tot_lsb  = 0;      // ToT in LSB
    uint32_t energy_hg = 0;     // ADC amplitude, high gain (14 bit)
    uint32_t energy_lg = 0;     // ADC amplitude, low gain (14 bit)
    bool     has_tot    = false;
    bool     has_energy = false;
};

struct DecodedEvent {
    int      link = 0;
    int      node = 0;
    int      dqf  = 0;
    uint64_t trgid  = 0;
    uint64_t tstamp = 0;
    std::vector<Hit> hits;
};

// Decode the payload of a raw event according to its data qualifier.
// Returns false if the event is not a data event for the requested mode
// (service/start/test/counting/wave or filtered out).
bool decodeEvent(const RawEvent& ev, AcqMode mode, DecodedEvent& out);

// True if the data qualifier is a timing or spectroscopy data event
// (i.e. not service/start/test/counting/wave).
bool isDataDqf(uint8_t dqf);

const char* acqModeName(AcqMode m);
bool parseAcqMode(const std::string& s, AcqMode& m);
