#pragma once
#include <cstdint>
#include <string>

enum class InstructionType{ PRINT, DECLARE, ADD, SUBTRACT, SLEEP, READ, WRITE, NONE };

struct Operand {
    bool isVariable = false;
    std::string name; //already empty string upon declaration
    uint16_t value = 0;
};

struct Instruction {
    InstructionType type = InstructionType::NONE;
    std::string target;
    uint16_t value = 0;
    Operand operand1;
    Operand operand2;

    // mco2
    uint32_t address = 0;   //READ var addr / WRITE addr value (value goes in operand1)
    std::string message;    //PRINT("message" + var): the text part; the var (if any) goes in operand1
};
