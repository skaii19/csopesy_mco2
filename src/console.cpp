#include "console.h"
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <cctype>
#include <vector>

//trims spaces, tabs and \r\n from both ends
static void trim(std::string& s){
    s.erase(0, s.find_first_not_of(" \t\r\n"));
    s.erase(s.find_last_not_of(" \t\r\n") + 1);
}

//---------- screen -c instruction parsing ----------
//parseInstruction: one instruction, e.g. "ADD varA varA varB" or PRINT("Result: " + varC)
//parseInstructionList: semicolon-separated list (; inside quotes doesn't split, empty pieces skipped), 1-50 instructions

static bool isVarName(const std::string& s){
    if (s.empty() || !(std::isalpha((unsigned char)s[0]) || s[0] == '_')) return false;
    for (char c : s){
        if (!(std::isalnum((unsigned char)c) || c == '_')) return false;
    }
    return true;
}

//decimal number -> uint16, clamped to [0, 65535]
static bool parseValue(const std::string& s, uint16_t& out){
    if (s.empty() || s.find_first_not_of("0123456789") != std::string::npos) return false;
    if (s.size() > 18){ out = 65535; return true; }  //too long for stoull, clamp
    unsigned long long v = std::stoull(s);
    out = (uint16_t)(v > 65535 ? 65535 : v);
    return true;
}

//"0x500" (or "500") -> address
static bool parseAddress(const std::string& s, uint32_t& out){
    std::string hex = s;
    if (hex.size() > 2 && hex[0] == '0' && (hex[1] == 'x' || hex[1] == 'X')) hex = hex.substr(2);
    if (hex.empty() || hex.size() > 8 || hex.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos)
        return false;
    out = (uint32_t)std::stoul(hex, nullptr, 16);
    return true;
}

//operand is a variable name or a number
static bool parseOperand(const std::string& s, Operand& op){
    if (isVarName(s)){
        op.isVariable = true;
        op.name = s;
        return true;
    }
    op.isVariable = false;
    return parseValue(s, op.value);
}

//PRINT(...) contents: "text", var, or "text" + var
static bool parsePrint(std::string inside, Instruction& ins, std::string& error){
    trim(inside);
    if (inside.empty()){ error = "PRINT needs a message"; return false; }

    std::string varPart;

    if (inside[0] == '"'){
        size_t close = inside.find('"', 1);
        if (close == std::string::npos){ error = "PRINT message is missing a closing quote"; return false; }
        ins.message = inside.substr(1, close - 1);

        std::string rest = inside.substr(close + 1);
        trim(rest);
        if (rest.empty()) return true;  //PRINT("text")
        if (rest[0] != '+'){ error = "PRINT expects + between message and variable"; return false; }
        varPart = rest.substr(1);
    }
    else {
        varPart = inside;  //PRINT(var)
    }

    trim(varPart);
    if (!isVarName(varPart)){ error = "PRINT variable \"" + varPart + "\" is not a valid name"; return false; }
    ins.operand1.isVariable = true;
    ins.operand1.name = varPart;
    return true;
}

static bool parseInstruction(const std::string& raw, Instruction& ins, std::string& error){
    std::string text = raw;
    trim(text);
    ins = Instruction{};

    //PRINT has parentheses instead of spaces, handle it first
    if (text.rfind("PRINT", 0) == 0){
        size_t open = text.find('(');
        size_t close = text.rfind(')');
        std::string between = (open == std::string::npos) ? "" : text.substr(5, open - 5);
        trim(between);
        if (open == std::string::npos || close == std::string::npos || close < open || !between.empty()){
            error = "PRINT must be written as PRINT(...)";
            return false;
        }
        ins.type = InstructionType::PRINT;
        return parsePrint(text.substr(open + 1, close - open - 1), ins, error);
    }

    std::istringstream words(text);
    std::vector<std::string> w;
    std::string word;
    while (words >> word) w.push_back(word);

    if (w.empty()){ error = "empty instruction"; return false; }
    const std::string& op = w[0];

    if (op == "DECLARE" && w.size() == 3){
        ins.type = InstructionType::DECLARE;
        ins.target = w[1];
        if (isVarName(w[1]) && parseValue(w[2], ins.value)) return true;
    }
    else if ((op == "ADD" || op == "SUBTRACT") && w.size() == 4){
        ins.type = (op == "ADD") ? InstructionType::ADD : InstructionType::SUBTRACT;
        ins.target = w[1];
        if (isVarName(w[1]) && parseOperand(w[2], ins.operand1) && parseOperand(w[3], ins.operand2)) return true;
    }
    else if (op == "SLEEP" && w.size() == 2){
        ins.type = InstructionType::SLEEP;
        if (parseValue(w[1], ins.value) && ins.value <= 255) return true;  //X is uint8
    }
    else if (op == "READ" && w.size() == 3){
        ins.type = InstructionType::READ;
        ins.target = w[1];
        if (isVarName(w[1]) && parseAddress(w[2], ins.address)) return true;
    }
    else if (op == "WRITE" && w.size() == 3){
        ins.type = InstructionType::WRITE;
        if (parseAddress(w[1], ins.address) && parseOperand(w[2], ins.operand1)) return true;
    }

    error = "invalid instruction \"" + text + "\"";
    return false;
}

static bool parseInstructionList(const std::string& text, std::vector<Instruction>& out, std::string& error){
    out.clear();

    //split on ; but not inside quotes
    std::vector<std::string> pieces;
    std::string current;
    bool inQuotes = false;
    for (char c : text){
        if (c == '"') inQuotes = !inQuotes;
        if (c == ';' && !inQuotes){
            pieces.push_back(current);
            current.clear();
        }
        else current += c;
    }
    pieces.push_back(current);

    for (std::string& piece : pieces){
        trim(piece);
        if (piece.empty()) continue;

        Instruction ins;
        if (!parseInstruction(piece, ins, error)) return false;
        out.push_back(ins);
    }

    if (out.empty() || out.size() > 50){
        error = "instruction count must be between 1 and 50";
        return false;
    }
    return true;
}

//memory size for screen -s / screen -c: digits only, power of 2, [64, 65536]
static bool parseMemSize(const std::string& s, uint64_t& out){
    if (s.empty() || s.size() > 6 || s.find_first_not_of("0123456789") != std::string::npos) return false;
    out = std::stoull(s);
    return out >= 64 && out <= 65536 && (out & (out - 1)) == 0;
}

void Console::printHeader() const {
    std::cout << "  ____ ____   ___  ____  _____ ______   __\n";
    std::cout << " / ___/ ___| / _ \\|  _ \\| ____/ ___\\ \\ / /\n";
    std::cout << "| |   \\___ \\| | | | |_) |  _| \\___ \\\\ V / \n";
    std::cout << "| |___ ___) | |_| |  __/| |___ ___) || |  \n";
    std::cout << " \\____|____/ \\___/|_|   |_____|____/ |_|  \n";
    std::cout << "-------------------------------------------\n";
    std::cout << "Welcome to CSOPESY Emulator!\n\n";
    std::cout << "Developers:\n";
    std::cout << "Chua, Lim, Ong, Xu\n\n";
    std::cout << "Last updated: 11-04-2026\n";
    std::cout << "-------------------------------------------\n\n";
}

void Console::clearScreen() const {
    std::system("cls");   //Windows command; on Linux/Mac it would be "clear"
}

void Console::printProcessSmi(const ProcessInfo& info) const {
    std::cout << "\nProcess name: " << info.name << "\n";
    std::cout << "ID: " << info.id << "\n";
    std::cout << "Logs:\n";
    for (const std::string& line : info.logs){
        std::cout << line << "\n";
    }
    std::cout << "\n";

    if (info.terminated){
        std::cout << "Shut down: memory access violation at " << info.violationTime << ".\n\n";
    }
    else if (info.finished){
        std::cout << "Finished!\n\n";
    }
    else{
        std::cout << "Current instruction line: " << info.currentLine << "\n";
        std::cout << "Lines of code: " << info.totalLines << "\n\n";
    }
}

//main-menu process-smi: summary like nvidia-smi (spec mockup p. 4), memory in bytes
std::string Console::buildProcessSmi() const {
    SystemReport r = scheduler->getReport();
    std::ostringstream out;

    int cpuUtil = r.totalCores ? (r.coresUsed * 100 / r.totalCores) : 0;
    uint64_t memUtil = r.memory.total ? (r.memory.used * 100 / r.memory.total) : 0;

    out << "--------------------------------------------\n";
    out << "| PROCESS-SMI V01.00 Driver Version: 01.00 |\n";
    out << "--------------------------------------------\n";
    out << "CPU-Util: " << cpuUtil << "%\n";
    out << "Memory Usage: " << r.memory.used << "B / " << r.memory.total << "B\n";
    out << "Memory Util: " << memUtil << "%\n";
    out << "============================================\n";
    out << "Running processes and memory usage:\n";
    out << "--------------------------------------------\n";

    //std::left + std::setw(n): pad the next value with spaces to n characters, so columns line up
    for (const ProcessInfo& p : r.running){
        out << std::left << std::setw(12) << p.name << " " << p.memInFrames << "B\n";
    }

    out << "--------------------------------------------\n";

    return out.str();
}

//the process screen after screen -s / screen -r
bool Console::screenLoop(const std::string& name){
    clearScreen();

    ProcessInfo info;
    if (scheduler->getProcessInfo(name, info)){
        printProcessSmi(info);
    }

    std::string command;
    while (true){
        std::cout << "root:\\> ";
        if (!std::getline(std::cin, command)){
            return false;
        }
        trim(command);

        if (command.empty()){
            continue;
        }

        if (command == "exit"){
            clearScreen();
            printHeader();
            return true;
        }

        //inside a screen, process-smi shows this process's info and logs (same as MO1)
        else if (command == "process-smi"){
            if (scheduler->getProcessInfo(name, info)){
                printProcessSmi(info);
            }
        }

        else{
            std::cout << "Unrecognized command.\n";
        }
    }
}

std::string Console::buildReport() const {
    SystemReport r = scheduler->getReport();
    std::ostringstream out;   //like a cout that writes into a string instead of the screen

    int utilization = r.totalCores ? (r.coresUsed * 100 / r.totalCores) : 0;
    out << "CPU utilization: " << utilization << "%\n";
    out << "Cores used: " << r.coresUsed << "\n";
    out << "Cores available: " << (r.totalCores - r.coresUsed) << "\n\n";
    out << "--------------------------------------\n";

    //std::left + std::setw(n): pad the next value with spaces to n characters, so columns line up
    out << "Running processes:\n";
    for (const ProcessInfo& p : r.running){
        out << std::left << std::setw(12) << p.name
            << "(" << p.creationTime << ")   "
            << "Core: " << std::setw(5) << p.coreID
            << p.currentLine << " / " << p.totalLines << "\n";
    }

    out << "\nFinished processes:\n";
    for (const ProcessInfo& p : r.finished){
        out << std::left << std::setw(12) << p.name
            << "(" << p.creationTime << ")   "
            << std::setw(11) << (p.terminated ? "Terminated" : "Finished")
            << p.currentLine << " / " << p.totalLines << "\n";
    }
    out << "--------------------------------------\n";

    return out.str();
}

//vmstat: like Linux "vmstat -s", one right-aligned number per line
std::string Console::buildVmstat() const {
    VmStat v = scheduler->getVmStat();
    std::ostringstream out;

    auto row = [&out](uint64_t value, const std::string& label){
        out << std::right << std::setw(12) << value << " " << label << "\n";
    };

    row(v.memory.total, "B total memory");
    row(v.memory.used, "B used memory");
    row(v.memory.free, "B free memory");
    row(v.idleTicks, "idle cpu ticks");
    row(v.activeTicks, "active cpu ticks");
    row(v.totalTicks, "total cpu ticks");
    row(v.memory.paged_in, "pages paged in");
    row(v.memory.paged_out, "pages paged out");

    return out.str();
}

void Console::run(){

    std::string command;
    std::string error;

    printHeader();

    while (true){

        std::cout << "root:\\> ";

        if (!std::getline(std::cin, command)) {
            break;          // exit loop when no more input, same as "exit"
                            //if input is from file/piped or user inputs Ctrl+Z then Enter (for Windows)
        }

        trim(command);

        if (command.empty()) {
            continue;       // skip the rest of this iteration
        }

        //split into words: "screen -s p01" -> cmd="screen", flag="-s", name="p01"
        std::istringstream words(command);
        std::string cmd, flag, name, memSize;
        words >> cmd >> flag >> name >> memSize;

        if (command == "exit"){
            break;
        }

        else if (command == "initialize"){

            if (initialized){
                std::cout << "Already initialized.\n";   //config can't change while the scheduler is running
            }

            else if(config.load("config.txt", error)){
                initialized = true;
                scheduler = std::make_unique<Scheduler>(config);
                scheduler->start();   //spec: the scheduler runs as long as the console is alive
                std::cout << "Initialization successful.\n";
            }

            else{
                std::cout << "Initialization failed.\n";
                std::cout << "Error: " << error;
            }

        }

        else if (!initialized){
            std::cout << "Run initialize first.\n";
        }

        else if (cmd == "screen" && flag == "-s" && !name.empty() && !memSize.empty()){
            uint64_t mem = 0;
            if (!parseMemSize(memSize, mem)) {
                std::cout << "Invalid memory allocation.\n";
                continue;
            }
            if (scheduler->createProcess(name, mem)){
                if (!screenLoop(name)) break;
            }
            else{
                std::cout << "Process " << name << " already exists.\n";
            }
        }

        //screen -c <name> <mem> "<instr; instr; ...>"
        else if (cmd == "screen" && flag == "-c"){
            size_t firstQuote = command.find('"');
            size_t lastQuote = command.rfind('"');

            //the words before the instruction string: screen -c <name> [<mem>]
            std::istringstream head(command.substr(0, firstQuote));
            std::vector<std::string> parts;
            std::string part;
            while (head >> part) parts.push_back(part);

            if (firstQuote == std::string::npos || lastQuote == firstQuote || parts.size() < 3 || parts.size() > 4){
                std::cout << "Invalid command. Usage: screen -c <process_name> <process_memory_size> \"<instructions>\"\n";
                continue;
            }

            //memory size can be left out (the spec's samples do): then the largest allowed size is used,
            //so any address the instructions use (e.g. 0x500 in the spec's faulty_process) is valid
            uint64_t mem = 65536;
            if (parts.size() == 4 && !parseMemSize(parts[3], mem)){
                std::cout << "Invalid memory allocation.\n";
                continue;
            }

            //text between the outer quotes, with \" turned back into "
            std::string body = command.substr(firstQuote + 1, lastQuote - firstQuote - 1);
            std::string unescaped;
            for (size_t i = 0; i < body.size(); i++){
                if (body[i] == '\\' && i + 1 < body.size() && body[i + 1] == '"') continue;
                unescaped += body[i];
            }

            std::vector<Instruction> instructions;
            std::string parseError;
            if (!parseInstructionList(unescaped, instructions, parseError)){
                std::cout << "Invalid command. (" << parseError << ")\n";
                continue;
            }

            if (scheduler->createProcess(parts[2], mem, &instructions)){
                if (!screenLoop(parts[2])) break;
            }
            else{
                std::cout << "Process " << parts[2] << " already exists.\n";
            }
        }

        else if (cmd == "screen" && flag == "-r" && !name.empty()){
            ProcessInfo info;
            //spec: not found if it doesn't exist OR already finished
            bool found = scheduler->getProcessInfo(name, info);

            if (found && info.terminated){
                std::ostringstream addr;
                addr << "0x" << std::uppercase << std::hex << info.violationAddress;
                std::cout << "Process " << name << " shut down due to memory access violation error that occurred at "
                          << info.violationTime << ". " << addr.str() << " invalid.\n";
            }
            else if (found && !info.finished){
                if (!screenLoop(name)) break;
            }
            else{
                std::cout << "Process " << name << " not found.\n";
            }
        }

        else if (command == "screen -ls"){
            std::cout << buildReport() << "\n";
        }

        else if (command == "process-smi"){
            std::cout << buildProcessSmi() << "\n";
        }

        else if (command == "vmstat"){
            std::cout << buildVmstat() << "\n";
        }

        else if (command == "report-util"){
            std::ofstream file("csopesy-log.txt");
            file << buildReport();
            std::cout << "Report generated at " << std::filesystem::absolute("csopesy-log.txt").string() << "!\n";
        }

        else if (command == "scheduler-start"){
            if (scheduler->isGenerating()){
                std::cout << "Scheduler is already generating processes.\n";
            }
            else{
                scheduler->startGenerating();
                std::cout << "Scheduler started generating processes.\n";
            }
        }

        else if (command == "scheduler-stop"){
            if (!scheduler->isGenerating()){
                std::cout << "Scheduler is not generating processes.\n";
            }
            else{
                scheduler->stopGenerating();
                std::cout << "Scheduler stopped generating processes.\n";
            }
        }

        else{
            std::cout << "Unrecognized command.\n";
        }
    }

}
