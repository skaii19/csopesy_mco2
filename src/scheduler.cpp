#include "scheduler.h"

constexpr int TICK_MS = 1;

Scheduler::Scheduler (const Config& con): config(con), generator(con),
    memory(std::make_unique<MemoryManager>(con)){
    //create number of cores stated in config
    for (int i = 0; i < config.numCpu; i++){
        cores.push_back(CPUCore(i));
    }
}

void Scheduler::addProcess(std::shared_ptr<Process> p){
    
    std::lock_guard<std::mutex> lock(mtx);
    addUnlocked(p);
}

void Scheduler::addUnlocked(std::shared_ptr<Process> p){
    allProcesses.push_back(p);
    readyQueue.push_back(p);
    byName[p->getName()] = p;
}

//assign ready processes to idle cores, in queue order
void Scheduler::fillCores(){

    for (CPUCore& core : cores){
        if (!core.isIdle() || readyQueue.empty()){
            continue;
        }

        std::shared_ptr<Process> p = readyQueue.front();

        if (!memory->contains(p->getID())){
            if (p->getMemorySize() > config.maxOverallMem){
                break;  //can never fit in memory
            }
            memory->allocate(p->getID(), p->getName(), p->getMemorySize());
        }

        if (memory->resident_pages(p->getID()) == 0){
            if (memory->claimable_frames() == 0){
                break;  //no frame, wait
            }
            memory->touch_symbol_table(p->getID());  //page fault on assignment
        }

        readyQueue.pop_front();
        core.assign(p);
        memory->set_on_core(p->getID(), true);
    }
}

void Scheduler::tick(){

    //assign cores if idle
    fillCores();

    //run each core
    for (CPUCore& core : cores){
        if (!core.isIdle() && core.getProcess()->needsInstructions()){
            generator.fillInstructions(*core.getProcess());   //generated processes get their instructions as they run
        }

        core.tick(config.delayPerExec, memory.get());

        if (core.executedLastTick()) activeTicks++;
        else idleTicks++;
    }

    std::vector<std::shared_ptr<Process>> stillSleeping;

    for (std::shared_ptr<Process> p : sleepList){

        p->decrementSleep();

        //set state to ready when sleep ticks reach 0
        if (!p->getSleepTicks()){
            if (p->hasInsLeft()){
                p->setState(State::READY);
                readyQueue.push_back(p);
            }
            else{
                p->setState(State::FINISHED);
                memory->release(p->getID());
            }
        }

        else {
            stillSleeping.push_back(p);
        }
    }

    sleepList = stillSleeping;

    //release finished/sleeping processes from cores
    for (CPUCore& core : cores){
        if (core.isIdle()){ //if no prrocess skip to next core
            continue;     
        }

        if (core.getProcess()->isFinished() || core.getProcess()->isTerminated()){
            std::shared_ptr<Process> p = core.release();
            memory->release(p->getID());   //free frames
        }

        else if (core.getProcess()->isSleeping()){
            std::shared_ptr<Process> p = core.release();
            memory->set_on_core(p->getID(), false);   //off a core: its frames can be taken by page faults
            p->dropInstructions();                    //waiting processes keep no instruction list
            sleepList.push_back(p);
        }

        else if (config.scheduler == "rr" && core.getTicksUsed() >= config.quantumCycles){
           std::shared_ptr<Process> p = core.release();
            memory->set_on_core(p->getID(), false);
            p->dropInstructions();
            p->setState(State::READY);
            readyQueue.push_back(p);
        }
    }

    fillCores();
    
    cpuTicks++;

    memory->flush_backing_store();

    if (generating && cpuTicks % config.batchProcessFreq == 0){
        generateUnlocked();
    }
}

uint64_t Scheduler::getTicks() const { 
    std::lock_guard<std::mutex> lock(mtx);
    return cpuTicks; }

std::vector<std::shared_ptr<Process>> Scheduler::getAllProcesses() const { 
    std::lock_guard<std::mutex> lock(mtx);
    return allProcesses; }

void Scheduler::start(){
    if (running){
        return;
    }
    
    running = true;
    worker = std::thread(&Scheduler::loop, this);
}
    
void Scheduler::loop(){

    auto start = std::chrono::steady_clock::now();
    uint64_t done = 0; //ticks run since this loop() started (local, so start()/stop()/start() begins again from 0)

    while (running){

        uint64_t elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                               std::chrono::steady_clock::now() - start).count();
        uint64_t target = elapsed / TICK_MS; //ticks that should have happened by now

        //catch up, e.g. after a ~16ms sleep this runs ~16 ticks
        while (done < target && running){
            {
                std::lock_guard<std::mutex> lock(mtx); //lock per tick, so the console can get in between catch-up ticks
                tick();
            }
            done++;
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(1)); //outside the lock; how long it really sleeps doesn't matter anymore
    }
}

void Scheduler::stop(){
    running = false;
    if (worker.joinable()) //checks if there's an existing thread for worker
        worker.join(); //console thread waits for worker thread to finish b4 continuing
}
      
Scheduler::~Scheduler(){ stop(); }


void Scheduler::generateUnlocked(){
    std::string name;
    do {
        std::string num = std::to_string(nextAutoNum++);
        if (num.size() < 2) num = "0" + num;  //p01..p09, then p10, p100, p1240
        name = "p" + num;
    } while (byName.count(name));

    std::shared_ptr<Process> p = generator.generate(name, nextID++);
    addUnlocked(p);   //its memory is allocated when it is first assigned a core (fillCores)
}

void Scheduler::startGenerating(){
    std::lock_guard<std::mutex> lock(mtx);
    generating = true;
}

void Scheduler::stopGenerating(){
    std::lock_guard<std::mutex> lock(mtx);
    generating = false;
}

bool Scheduler::isGenerating() const {
    std::lock_guard<std::mutex> lock(mtx);
    return generating;
}

std::shared_ptr<Process> Scheduler::createProcess(const std::string& name, std::uint64_t mem,
                                                  const std::vector<Instruction>* instructions){
    std::lock_guard<std::mutex> lock(mtx);

    if (byName.count(name)){ //names must be unique so screen -r knows which one you mean
        return nullptr;
    }

    std::shared_ptr<Process> p;

    // screen -c
    if (instructions){
        p = std::make_shared<Process>(name, nextID++);
        for (const Instruction& ins : *instructions){
            p->addInstruction(ins);
        }
    }
    // screen -s
    else {
        p = generator.generate(name, nextID++, mem);
    }

    p->setMemory(mem);
    addUnlocked(p);
    return p;
}

ProcessInfo Scheduler::snapshot(const std::shared_ptr<Process>& p, bool withLogs) const {
    ProcessInfo info;
    info.name = p->getName();
    info.id = p->getID();
    info.memSize = p->getMemorySize();
    if (memory->contains(p->getID())){   //finished processes have released their memory
        info.memInFrames = memory->resident_pages(p->getID()) * config.memPerFrame;
    }
    info.creationTime = p->getCreationTime();
    if (withLogs) info.logs = p->getLogs();  //copies the vector
    info.currentLine = p->getCurrentLine();
    info.totalLines = p->getTotalLines();
    info.coreID = p->getCoreID();
    info.finished = p->isFinished();
    info.terminated = p->isTerminated();
    info.violationTime = p->getViolationTime();
    info.violationAddress = p->getViolationAddress();
    return info;
}

bool Scheduler::getProcessInfo(const std::string& name, ProcessInfo& out) const {
    std::lock_guard<std::mutex> lock(mtx);

    auto it = byName.find(name);
    if (it == byName.end()){
        return false;
    }

    out = snapshot(it->second, true);
    return true;
}

SystemReport Scheduler::getReport() const {
    std::lock_guard<std::mutex> lock(mtx);

    SystemReport r;
    r.totalCores = cores.size();
    r.memory = memory->statistics();

    for (const CPUCore& core : cores){
        if (core.executedLastTick()){
            r.coresUsed++;
        }
        if (!core.isIdle()){
            r.running.push_back(snapshot(core.getProcess(), false));
        }
    }

    for (const std::shared_ptr<Process>& p : allProcesses){
        if (p->isFinished() || p->isTerminated()){
            r.finished.push_back(snapshot(p, false));
        }
    }

    return r;
}

VmStat Scheduler::getVmStat() const {
    std::lock_guard<std::mutex> lock(mtx);

    VmStat v;
    v.memory = memory->statistics();
    v.idleTicks = idleTicks;
    v.activeTicks = activeTicks;
    v.totalTicks = idleTicks + activeTicks;
    return v;
}
