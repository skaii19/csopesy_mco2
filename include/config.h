#pragma once  //make sure only included once
#include <string>
#include <cstdint>

struct Config{
    int numCpu = 0; 
    std::string scheduler = "";
    uint64_t quantumCycles = 0;
    uint64_t batchProcessFreq = 0;
    uint64_t minIns = 0;
    uint64_t maxIns = 0;
    uint64_t delayPerExec = UINT64_MAX;

    // mco2 additions

    uint64_t maxOverallMem = 0;
    uint64_t memPerFrame = 0;
    uint64_t minMemPerProc = 0;
    uint64_t maxMemPerProc = 0;

    bool load(const std::string& path, std::string& error);
};