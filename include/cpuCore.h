#pragma once
#include <memory>
#include "process.h"

class MemoryManager;

class CPUCore{

private:
    int id;
    std::shared_ptr<Process> current;
    uint64_t ticksUsed = 0;
    bool executed = false;

public:
    explicit CPUCore(int id);
    
    //getters
    std::shared_ptr<Process> getProcess() const;
    int getID() const;
    uint64_t getTicksUsed() const;
    bool executedLastTick() const;

    //others
    bool isIdle() const;
    void assign (std::shared_ptr<Process> p); //assign process to core
    std::shared_ptr<Process> release(); //remove process from core
    void tick(uint64_t delayPerExec, MemoryManager* mem);
    
};
