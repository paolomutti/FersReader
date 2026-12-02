#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include <functional>
#include <map>

// One raw event extracted from a DT5215 concentrator data block.
struct RawEvent {
    int      link    = 0;   // TDlink / optical link (0..7) -> board here
    int      node    = 0;   // board id inside the chain
    uint8_t  dqf     = 0;   // data qualifier (FersDtq)
    bool     crc_err = false;
    uint64_t trgid   = 0;   // trigger id (56 bit)
    uint64_t tstamp  = 0;   // time stamp in clock LSB (56 bit)
    uint64_t pktid   = 0;   // packet id (56 bit)
    uint32_t evsize  = 0;   // payload size in 32-bit words
    std::vector<uint32_t> payload;  // evsize words
};

struct RawReaderStats {
    uint64_t files        = 0;
    uint64_t blocks       = 0;
    uint64_t events       = 0;
    uint64_t skipped_words = 0;   // words skipped while re-syncing
    uint64_t crc_errors   = 0;
    std::map<int, uint64_t> per_link;    // events per link
    std::map<int, uint64_t> per_dqf;     // events per data qualifier
};

// Streaming reader for FERS raw (.frd) files: parses the concentrator data
// blocks (0xFFFFFFFF tag, descriptor table, data area) and calls back one
// RawEvent at a time.
class RawFileReader {
public:
    using EventCallback = std::function<void(const RawEvent&)>;

    // Read one file, invoking cb for every event found.
    // Returns false on I/O error.
    bool readFile(const std::string& path, const EventCallback& cb,
                  RawReaderStats* stats = nullptr);

    // Read a list of files.
    bool readFiles(const std::vector<std::string>& paths, const EventCallback& cb,
                   RawReaderStats* stats = nullptr);

private:
    bool readWord(uint32_t* w);
    bool skipWords(uint64_t n);

    FILE* fp_ = nullptr;
    std::string cur_path_;
    RawReaderStats* st_ = nullptr;
    EventCallback cb_;
    uint64_t pos_ = 0;   // words read since file open
};
