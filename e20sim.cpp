/*
CS-UY 2214
Adapted from Jeff Epstein
Starter code for E20 simulator
sim.cpp
*/

#include <cstddef>
#include <iostream>
#include <string>
#include <vector>
#include <fstream>
#include <iomanip>
#include <regex>
#include <cstdlib>

using namespace std;

// Some helpful constant values that we'll be using.
size_t const static NUM_REGS = 8;
size_t const static MEM_SIZE = 1<<13;
size_t const static REG_SIZE = 1<<16;

/*
    Loads an E20 machine code file into the list
    provided by mem. We assume that mem is
    large enough to hold the values in the machine
    code file.

    @param f Open file to read from
    @param mem Array represetnting memory into which to read program
*/
void load_machine_code(ifstream &f, unsigned mem[]) {
    regex machine_code_re("^ram\\[(\\d+)\\] = 16'b(\\d+);.*$");
    size_t expectedaddr = 0;
    string line;
    while (getline(f, line)) {
        smatch sm;
        if (!regex_match(line, sm, machine_code_re)) {
            cerr << "Can't parse line: " << line << endl;
            exit(1);
        }
        size_t addr = stoi(sm[1], nullptr, 10);
        unsigned instr = stoi(sm[2], nullptr, 2);
        if (addr != expectedaddr) {
            cerr << "Memory addresses encountered out of sequence: " << addr << endl;
            exit(1);
        }
        if (addr >= MEM_SIZE) {
            cerr << "Program too big for memory" << endl;
            exit(1);
        }
        expectedaddr ++;
        mem[addr] = instr;
    }
}

/*
    Prints the current state of the simulator, including
    the current program counter, the current register values,
    and the first memquantity elements of memory.

    @param pc The final value of the program counter
    @param regs Final value of all registers
    @param memory Final value of memory
    @param memquantity How many words of memory to dump
*/
void print_state(unsigned pc, unsigned regs[], unsigned memory[], size_t memquantity) {
    cout << setfill(' ');
    cout << "Final state:" << endl;
    cout << "\tpc=" <<setw(5)<< pc << endl;

    for (size_t reg=0; reg<NUM_REGS; reg++)
        cout << "\t$" << reg << "="<<setw(5)<<regs[reg]<<endl;

    cout << setfill('0');
    bool cr = false;
    for (size_t count=0; count<memquantity; count++) {
        cout << hex << setw(4) << memory[count] << " ";
        cr = true;
        if (count % 8 == 7) {
            cout << endl;
            cr = false;
        }
    }
    if (cr)
        cout << endl;
}

void simulate(unsigned mem[], unsigned regs[], unsigned& pc) {
    while (true) {
        unsigned instruction = mem[pc & (MEM_SIZE - 1)];
        unsigned opcode  = (instruction >> 13) & 7;

        // three register arguments
        if (opcode == 0) {
            unsigned regSrcA = (instruction >> 10) & 7;
            unsigned regSrcB = (instruction >> 7) & 7;
            unsigned regDst = (instruction >> 4) & 7;
            unsigned operation = instruction & 15;

            if (operation == 0) { regs[regDst] = (regs[regSrcA] + regs[regSrcB]) & (REG_SIZE - 1); } //add
            else if (operation == 1) { regs[regDst] = (regs[regSrcA] - regs[regSrcB]) & (REG_SIZE - 1); } //sub
            else if (operation == 2)  { regs[regDst] = (regs[regSrcA] | regs[regSrcB]) & (REG_SIZE - 1); } //or
            else if (operation == 3) { regs[regDst] = (regs[regSrcA] & regs[regSrcB]) & (REG_SIZE - 1); } //and
            else if (operation == 4) { regs[regDst] = (regs[regSrcA] < regs[regSrcB]) ? 1 : 0; } //slt
            else if (operation == 8) { //jr
                pc = regs[regSrcA]; 
                continue; 
            }

            regs[0] = 0;
        }
        // two register arguments
        else if (opcode == 7) { //slti
            unsigned regSrc = (instruction >> 10) & 7;
            unsigned regDst = (instruction >> 7) & 7;
            int imm = instruction & 127;

            if (imm >= 64) { imm -= 128; }

            unsigned imm_u = (unsigned short)imm;

            regs[regDst] = (regs[regSrc] < imm_u) ? 1 : 0;

            regs[0] = 0;
        }
        else if (opcode  == 4) { //lw
            unsigned regAddr = (instruction >> 10) & 7;
            unsigned regDst = (instruction >> 7) & 7;
            int imm = instruction & 127;

            if (imm >= 64) { imm -= 128; }

            regs[regDst] = mem[(regs[regAddr] + imm) & (MEM_SIZE - 1)];
            regs[0] = 0;
        }
        else if (opcode == 5) { //sw
            unsigned regAddr = (instruction >> 10) & 7;
            unsigned regSrc = (instruction >> 7) & 7;
            int imm = instruction & 127;

            if (imm >= 64) { imm -= 128; }

            mem[(regs[regAddr] + imm) & (MEM_SIZE - 1)] = regs[regSrc];
        }
        else if (opcode == 6) { //jeq
            unsigned regA = (instruction >> 10) & 7;
            unsigned regB = (instruction >> 7) & 7;
            int imm = instruction & 127;

            if (imm >= 64) { imm -= 128; }

            if (regs[regA] == regs[regB]) {
                pc = (pc + 1 + imm) & (REG_SIZE - 1);
                continue;
            }
        }
        else if (opcode == 1) { //addi
            unsigned regSrc = (instruction >> 10) & 7;
            unsigned regDst = (instruction >> 7) & 7;
            int imm = instruction & 127;

            if (imm >= 64) { imm -= 128; }

            regs[regDst] = (regs[regSrc] + imm) & (REG_SIZE - 1);
            regs[0] = 0;
        }
        // no register argument
        else if (opcode == 2) { //j imm
            unsigned imm = instruction & (MEM_SIZE - 1);
            if (pc == imm) {
                break;
            }
            pc = imm;
            continue;
        }
        else if (opcode == 3) { //jal imm
            unsigned imm = instruction & (MEM_SIZE - 1);
            regs[7] = (pc + 1) & (REG_SIZE - 1);

            regs[0] = 0;

            pc = imm;
            continue;
        }

        ++pc;
    }
    
}

/**
    Main function
    Takes command-line args as documented below
*/
int main(int argc, char *argv[]) {
    /*
        Parse the command-line arguments
    */
    char *filename = nullptr;
    bool do_help = false;
    bool arg_error = false;
    for (int i=1; i<argc; i++) {
        string arg(argv[i]);
        if (arg.rfind("-",0)==0) {
            if (arg== "-h" || arg == "--help")
                do_help = true;
            else
                arg_error = true;
        } else {
            if (filename == nullptr)
                filename = argv[i];
            else
                arg_error = true;
        }
    }
    /* Display error message if appropriate */
    if (arg_error || do_help || filename == nullptr) {
        cerr << "usage " << argv[0] << " [-h] filename" << endl << endl;
        cerr << "Simulate E20 machine" << endl << endl;
        cerr << "positional arguments:" << endl;
        cerr << "  filename    The file containing machine code, typically with .bin suffix" << endl<<endl;
        cerr << "optional arguments:"<<endl;
        cerr << "  -h, --help  show this help message and exit"<<endl;
        return 1;
    }

    ifstream f(filename);
    if (!f.is_open()) {
        cerr << "Can't open file "<<filename<<endl;
        return 1;
    }
    // TODO: your code here. Load f and parse using load_machine_code
    unsigned mem[MEM_SIZE] = {0};
    unsigned regs[NUM_REGS] = {0};
    unsigned pc = 0;
    load_machine_code(f, mem);

    // TODO: your code here. Do simulation.
    simulate(mem, regs, pc);

    // TODO: your code here. print the final state of the simulator before ending, using print_state
    print_state(pc, regs, mem, 128);
    return 0;
}
//ra0Eequ6ucie6Jei0koh6phishohm9
