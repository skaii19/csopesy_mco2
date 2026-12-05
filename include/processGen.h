#pragma once
#include <memory>
#include <random>
#include <string>
#include <vector>
#include "config.h"
#include "process.h"

class ProcessGenerator {

    private:
        Config config;
        std::mt19937_64 rng; //random number generator, like java.util.Random
        uint64_t currentMem = 64;  //memory size of the process being generated, so READ/WRITE addresses fit it

        uint64_t randomMemSize();  //power of 2 between min-mem-per-proc and max-mem-per-proc

        uint64_t randBetween(uint64_t lo, uint64_t hi); //inclusive on both ends
        std::string randomVar();
        Operand randomOperand();
        Instruction randomSimple();
        std::vector<Instruction> generateBlock(uint64_t count, int depth);

    public:
        static constexpr int MAX_FOR_DEPTH = 3;   //spec: for loops can be nested up to 3 times
        static constexpr uint64_t MAX_REPEATS = 5;  //max times a FOR repeats its body
        static constexpr uint64_t MAX_BODY = 5;   //max instructions directly inside one FOR body (before expansion)
        static constexpr uint64_t CHUNK = 50;     //instructions made at a time for a running process

        explicit ProcessGenerator(const Config& con);  //random seed, different every run

        //makes a process whose instruction count is between min-ins and max-ins (after FOR expansion)
        //memSize: the process's memory size (screen -s); 0 = random between min/max-mem-per-proc (scheduler-start)
        std::shared_ptr<Process> generate(const std::string& name, uint64_t id, uint64_t memSize = 0);

        //makes the next (up to CHUNK) random instructions of a generated process; called while it is on a core
        void fillInstructions(Process& p);
};
