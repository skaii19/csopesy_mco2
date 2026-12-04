
#include "config.h"
#include <fstream>
#include <string>
#include <iostream>
#include <sstream>

static bool isPosi(const std::string& value) {
    return value.find_first_not_of("0123456789") == std::string::npos;
}

bool Config::load(const std::string& path, std::string& error){
    
    bool isValid = true;
    error = "";
    std::string line;

    //open config.txt
    std::ifstream file(path);
    if (!file.is_open()){
        error = "Failed to open " + path;
        return false;
    }

    //read per line, separate into keys and values
    while (std::getline(file, line)){
        std::istringstream iss(line);
        std::string key, value;
        iss >> key >> value;

        try {
            if (key == "num-cpu") {
                
                //check if negative
                if (!isPosi(value)) {
                    error += "Invalid value for " + key + "\n";
                    isValid = false;
                    continue;
                }

                numCpu = std::stoi(value);  //convert string to int
            }

            else if (key == "quantum-cycles"){
                
                if (!isPosi(value)) {
                    error += "Invalid value for " + key + "\n";
                    isValid = false;
                    continue;
                }

                quantumCycles = std::stoull(value);  //convert string to uint64_t
            }

            else if (key == "batch-process-freq"){
                if (!isPosi(value)) {
                    error += "Invalid value for " + key + "\n";
                    isValid = false;
                    continue;
                }
                
                batchProcessFreq = std::stoull(value);
            }

            else if (key == "min-ins"){

                if (!isPosi(value)) {
                    error += "Invalid value for " + key + "\n";
                    isValid = false;
                    continue;
                }

                minIns = std::stoull(value);
            }

            else if (key == "max-ins"){

                if (!isPosi(value)) {
                    error += "Invalid value for " + key + "\n";
                    isValid = false;
                    continue;
                }

                maxIns = std::stoull(value);
            }

            else if (key == "delays-per-exec" || key == "delay-per-exec"){  //spec spells it delays-per-exec; MO1 config used delay-per-exec

                if (!isPosi(value)) {
                    error += "Invalid value for " + key + "\n";
                    isValid = false;
                    continue;
                }

                delayPerExec = std::stoull(value);
            }

            else if (key=="scheduler"){
                if (value.size() >= 2 && value.front() == '"' && value.back() == '"') {  //>=2 is for one " as input
                    scheduler = value.substr(1, value.size() - 2);
                } 
                
                else {
                    scheduler = value;
                }
            }

            // mco2 additions

            else if (key == "max-overall-mem" || key == "min-mem-per-proc" ||
                     key == "max-mem-per-proc" || key == "mem-per-frame"){

                if (!isPosi(value)) {
                    error += "Invalid value for " + key + "\n";
                    isValid = false;
                    continue;
                }

                uint64_t num = std::stoull(value);

                if (key == "max-overall-mem")       maxOverallMem = num;
                else if (key == "mem-per-frame")    memPerFrame = num;
                else if (key == "min-mem-per-proc") minMemPerProc = num;
                else                                maxMemPerProc = num;
            }

        } catch (const std::exception&){
            error += "Invalid value for " + key + "\n";
            isValid = false;
            continue;
        }  
        
    }

    //range limit checks
    if (isValid) {

        if (numCpu < 1 || numCpu > 128) {
            error += "num-cpu must be between 1 and 128 (inclusive) or key is missing\n";
            isValid = false;
        }

        if (scheduler != "fcfs" && scheduler != "rr" ){
            error += "scheduler must either be \"rr\" or \"fcfs\" \n";
            isValid = false;
        }

        if (quantumCycles < 1 || quantumCycles > 4294967296) {
            error += "quantum-cycles must be between 1 and 4294967296 (inclusive) or key is missing\n";
            isValid = false;
        }

        if (batchProcessFreq < 1 || batchProcessFreq > 4294967296) {
            error += "batch-process-freq must be between 1 and 4294967296 (inclusive) or key is missing\n";
            isValid = false;
        }

        if (minIns < 1 || minIns > 4294967296) {
            error += "min-ins must be between 1 and 4294967296 (inclusive) or key is missing\n";
            isValid = false;
        }

        if (maxIns < 1 || maxIns > 4294967296) {
            error += "max-ins must be between 1 and 4294967296 (inclusive) or key is missing\n";
            isValid = false;
        }

        //no need to check below 0, because uint64_t can never be negative
        if (delayPerExec > 4294967296) {
            error += "delays-per-exec must be between 0 and 4294967296 (inclusive) or key is missing\n";
            isValid = false;
        }

        if (minIns > maxIns){
            error += "min-ins must be less than or equal to max-ins\n";
            isValid = false;
        }

        /*
        //for checking if data was stored in Config struct
        std::cout << numCpu << " " << scheduler << " " << quantumCycles << " "
            << batchProcessFreq << " " << minIns << " " << maxIns << " "
            << delayPerExec << "\n";
        */

        // mco2 additions

        //all memory values: [64, 65536] and a power of 2
        auto checkMem = [&](const std::string& key, uint64_t v){
            if (v < 64 || v > 65536 || (v & (v - 1)) != 0) {
                error += key + " must be a power of 2 between 64 and 65536 (inclusive) or key is missing\n";
                isValid = false;
            }
        };

        checkMem("max-overall-mem", maxOverallMem);
        checkMem("mem-per-frame", memPerFrame);
        checkMem("min-mem-per-proc", minMemPerProc);
        checkMem("max-mem-per-proc", maxMemPerProc);

        if (minMemPerProc > maxMemPerProc){
            error += "min-mem-per-proc must be less than or equal to max-mem-per-proc\n";
            isValid = false;
        }

        if (memPerFrame > maxOverallMem){
            error += "mem-per-frame must be less than or equal to max-overall-mem\n";
            isValid = false;
        }

    }

    return isValid;

}