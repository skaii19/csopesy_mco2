#include "process.h"
#include "utils.h"
#include "memoryManager.h"
#include <iostream>
#include <algorithm>

Process::Process(const std::string& name, uint64_t id)
    : name(name), ID(id){
        timestamp = getTimeNow();
    }

//getters
std::string Process::getName() const{ return name; }
uint64_t Process::getID() const { return ID; }
const std::vector<Instruction>& Process::getInsList() const { return instruction_list; }
uint64_t Process::getCurrentLine() const { return current_line; }
const std::map<std::string, uint16_t>& Process::getVariables() const { return variables; }
const std::vector<std::string>& Process::getLogs() const { return logs; }
State Process::getState() const { return state; }
uint16_t Process::getSleepTicks() const { return sleep_ticks; }
std::string Process::getCreationTime() const { return timestamp; }
int Process::getCoreID() const { return coreID; }
uint64_t Process::getDelayLeft () const { return delay_left; }
uint64_t Process::getTotalLines() const { return total_lines ? total_lines : instruction_list.size(); }
bool Process::needsInstructions() const {
    return total_lines && current_line < total_lines && current_line - chunk_start >= instruction_list.size();
}

uint64_t Process::getMemorySize() const { return memSize; }
std::string Process::getViolationTime() const { return violationTime; }
uint32_t Process::getViolationAddress() const { return violationAddress; }

//setters
void Process::setState(State s){ state = s; }
void Process::setPages(int p){ pagesRequired = p; }
void Process::setMemory(int m){ memSize = m; }
void Process::setCoreID(int id) { coreID = id; }
void Process::setDelayLeft (uint64_t d) { delay_left = d; }
void Process::setTotalLines(uint64_t n) { total_lines = n; }

//others
void Process::addInstruction(const Instruction& instruction) { instruction_list.push_back(instruction); }

void Process::setInstructions(std::vector<Instruction> next){
    instruction_list = std::move(next);
    chunk_start = current_line;
}

void Process::dropInstructions(){
    if (total_lines){
        std::vector<Instruction>().swap(instruction_list);  //frees the memory, unlike clear()
        chunk_start = current_line;
    }
}
bool Process::isFinished() const{ return state == State::FINISHED; }
bool Process::isTerminated() const{ return state == State::TERMINATED; }
bool Process::isSleeping() const{ return state == State::SLEEPING; }

//set operand to be given value or retrieve from variable list
uint16_t Process::resolve(const Operand& op){

    if (op.isVariable){
        auto it = variables.find(op.name);  //find, not [], so an undeclared variable doesn't sneak past the 32-variable limit
        return it == variables.end() ? 0 : it->second;
    }

    else
        return op.value;

}

//makes sure a variable exists before it is written
//new variables take a slot in the 64-byte symbol table (max 32); once full, the declaration is ignored
bool Process::ensureVar(const std::string& varName, MemoryManager* mem){
    if (mem){
        mem->touch_symbol_table(ID);  //symbol table page must be resident (page fault if not)
    }

    if (variables.count(varName)){
        return true;
    }

    if (mem && !mem->declare_variable(ID)){
        return false;
    }

    variables[varName] = 0;
    return true;
}

void Process::executeNext(MemoryManager* mem){

    if (current_line >= getTotalLines() || current_line - chunk_start >= instruction_list.size()){
        state = State::FINISHED; //for processes with 0 instructions, or just woke up form SLEEPING
        return;
    }

    const Instruction& ins = instruction_list[current_line - chunk_start];

    try {
        switch(ins.type){

            case InstructionType::PRINT:{
                std::string msg;
                if (ins.message.empty() && !ins.operand1.isVariable){
                    msg = "Hello world from " + name + "!";  //MO1 default (generated PRINT)
                }
                else {
                    msg = ins.message;
                    if (ins.operand1.isVariable){
                        msg += std::to_string(resolve(ins.operand1));
                    }
                }

                std::string line = "(" + getTimeNow() + ") Core:" + std::to_string(coreID) + " \"" + msg + "\"";
                logs.push_back(line);             // push_back works like ArrayList.add

                break;
            }

            case InstructionType::DECLARE:
                if (ensureVar(ins.target, mem))
                    variables[ins.target] = ins.value;
                break;

            case InstructionType::ADD:{
                //MO1: var1, var2 and var3 are automatically declared with 0 if not declared yet
                //(each takes a symbol table slot; ignored once 32 variables exist)
                bool targetDeclared = ensureVar(ins.target, mem);
                if (ins.operand1.isVariable) ensureVar(ins.operand1.name, mem);
                if (ins.operand2.isVariable) ensureVar(ins.operand2.name, mem);

                uint16_t result = std::clamp(resolve(ins.operand1) + resolve(ins.operand2), 0, 65535);
                if (targetDeclared)
                    variables[ins.target] = result;
                break;
            }

            case InstructionType::SUBTRACT:{
                //MO1: var1, var2 and var3 are automatically declared with 0 if not declared yet
                //(each takes a symbol table slot; ignored once 32 variables exist)
                bool targetDeclared = ensureVar(ins.target, mem);
                if (ins.operand1.isVariable) ensureVar(ins.operand1.name, mem);
                if (ins.operand2.isVariable) ensureVar(ins.operand2.name, mem);

                uint16_t result = std::clamp(resolve(ins.operand1) - resolve(ins.operand2), 0, 65535);
                if (targetDeclared)
                    variables[ins.target] = result;
                break;
            }

            case InstructionType::SLEEP:{
                sleep_ticks = ins.value;

                if (ins.value)  //only changes state if sleep ticks value is above 0
                    state = State::SLEEPING;
                break;
            }

            case InstructionType::READ:{
                uint16_t value = mem ? mem->read(ID, ins.address) : 0;
                if (ensureVar(ins.target, mem))
                    variables[ins.target] = value;
                break;
            }

            case InstructionType::WRITE:
                if (mem)
                    mem->write(ID, ins.address, resolve(ins.operand1));
                break;

            case InstructionType::NONE: break;
        }
    }
    catch (const AccessViolation& e){
        //spec: invalid address shuts the process down
        state = State::TERMINATED;
        violationTime = getClockTime();
        violationAddress = e.address();
        return;
    }

    //next instruction
    current_line++;
    
    if (current_line >= getTotalLines() && state != State::SLEEPING){
        state = State::FINISHED;
    }

}

void Process::decrementSleep(){
    if (sleep_ticks > 0) //sleep_ticks is uint16_t, so can't be negative
        sleep_ticks--;
}

bool Process::hasInsLeft() const{
    return current_line < getTotalLines();
}

void Process::decrementDelay(){
    if (delay_left > 0) //delay_left is uint16_t, so can't be negative
        delay_left--;
}
