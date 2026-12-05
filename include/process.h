#pragma once
#include <string>
#include <cstdint>
#include <vector>
#include <map>
#include "instruction.h"

class MemoryManager;

enum class State{READY, RUNNING, SLEEPING, FINISHED, TERMINATED}; //TERMINATED = shut down by memory access violation

class Process{

    private:
        std::string name;
        uint64_t ID;
        std::vector<Instruction> instruction_list; //list of instructions in a vector/array
        uint64_t current_line = 0;
        std::map<std::string, uint16_t> variables; //similar to hashmap
        std::vector<std::string> logs;
        State state = State::READY;
        uint16_t sleep_ticks = 0;
        std::string timestamp;
        int coreID = -1;  //no assigned core by default
        uint64_t delay_left = 0;
        uint64_t total_lines = 0;   //generated process: its instruction count (0 = screen -c, the list is everything)
        uint64_t chunk_start = 0;   //generated process: line number of instruction_list[0], which holds the next few lines

        // mco2
        uint64_t pagesRequired = 0;
        uint64_t memSize = 0;
        std::string violationTime;      //HH:MM:SS
        uint32_t violationAddress = 0;

        uint16_t resolve(const Operand& op);
        bool ensureVar(const std::string& varName, MemoryManager* mem); //false if the 32-variable symbol table is full

    public:

        Process(const std::string& name, uint64_t id);

        //getters
        std::string getName() const;
        uint64_t getID() const;
        const std::vector<Instruction>& getInsList() const;
        uint64_t getCurrentLine() const;
        const std::map<std::string, uint16_t>& getVariables() const;
        const std::vector<std::string>& getLogs() const;
        State getState() const;
        uint16_t getSleepTicks() const;
        std::string getCreationTime() const;
        int getCoreID() const;
        uint64_t getDelayLeft () const;
        uint64_t getTotalLines() const;
        bool needsInstructions() const;   //generated process that has run out of made instructions but isn't done

        // mco2
        uint64_t getMemorySize() const;
        std::string getViolationTime() const;
        uint32_t getViolationAddress() const;

        //setters
        void setState(State s);
        void setPages(int p);
        void setMemory(int m);
        void setCoreID(int id);
        void setDelayLeft (uint64_t d);
        void setTotalLines(uint64_t n);

        //others
        void addInstruction(const Instruction& instruction);
        void setInstructions(std::vector<Instruction> next);  //generated process: the next lines, from current_line on
        void dropInstructions();    //generated process leaving a core: forget the lines not run yet (made again later)
        void executeNext(MemoryManager* mem = nullptr);
        bool isFinished() const;
        bool isTerminated() const;
        bool isSleeping() const;
        void decrementSleep();
        bool hasInsLeft() const;
        void decrementDelay();


};