/*
CS-UY 2214
Adapted from Jeff Epstein
E20 cache simulator
simcache.cpp
*/

#include <cstddef>
#include <iostream>
#include <string>
#include <vector>
#include <fstream>
#include <iomanip>
#include <regex>
#include <cstdlib>
#include <list>

using namespace std;

static const size_t NUM_REGS = 8;
static const size_t MEM_SIZE = 1 << 13;  // 8192 cells
static const size_t REG_SIZE = 1 << 16;  // 65536

/*
    Prints out the correctly-formatted configuration of a cache.

    @param cache_name The name of the cache. "L1" or "L2"
    @param size The total size of the cache, measured in memory cells.
    @param assoc The associativity of the cache. One of [1,2,4,8,16]
    @param blocksize The blocksize of the cache. One of [1,2,4,8,16,32,64]
    @param num_rows The number of rows in the given cache.
*/
void print_cache_config(const string &cache_name, int size, int assoc,
                        int blocksize, int num_rows) {
    cout << "Cache " << cache_name << " has size " << size
         << ", associativity " << assoc
         << ", blocksize " << blocksize
         << ", rows " << num_rows << endl;
}

/*
    Prints out a correctly-formatted log entry.

    @param cache_name The name of the cache where the event occurred. "L1" or "L2"
    @param status The kind of cache event. "SW", "HIT", or "MISS"
    @param pc The program counter of the memory access instruction
    @param addr The memory address being accessed.
    @param row The cache row or set number where the data is stored.
*/
void print_log_entry(const string &cache_name, const string &status,
                     int pc, int addr, int row) {
    cout << left << setw(8) << cache_name + " " + status << right
         << " pc:" << setw(5) << pc
         << "\taddr:" << setw(5) << addr
         << "\trow:" << setw(4) << row << endl;
}

/*
    Loads an E20 machine code file into the memory array.

    @param f Open file to read from
    @param mem Array representing memory into which to read the program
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
        expectedaddr++;
        mem[addr] = instr;
    }
}

/*
    Represents a single cache with configurable size, associativity, and blocksize.
    Uses LRU replacement policy for associative caches.

    Each row stores up to `assoc` tags as a list ordered from LRU (front) to
    MRU (back).
*/
struct Cache {
    int blocksize;
    int assoc;
    int num_rows;
    // rows[i] is a list of tags in LRU order: front = LRU, back = MRU
    vector<list<int>> rows;

    /*
        Construct a cache with the given parameters.

        @param size Total cache size in cells (excludes metadata)
        @param assoc Number of blocks per row (associativity)
        @param blocksize Number of memory cells per block
    */
    Cache(int size, int assoc, int blocksize)
        : blocksize(blocksize), assoc(assoc),
          num_rows(size / (assoc * blocksize)),
          rows(size / (assoc * blocksize)) {}

    /*
        Compute the cache row number and tag for a given memory address.

        @param addr 13-bit memory address
        @param row_num Output: the row number
        @param tag Output: the tag
    */
    void locate(unsigned addr, int &row_num, int &tag) const {
        int block_index = addr / blocksize;
        row_num = block_index % num_rows;
        tag = block_index / num_rows;
    }

    /*
        Perform a read access (lw) on the cache.

        On a cache hit, the accessed block is moved to the MRU position.
        On a cache miss, the block is loaded into the cache, evicting the LRU
        block if the row is full.

        @param addr Memory address being read
        @param row_num Output: the row where the data resides
        @return true if the access was a hit, false if it was a miss
    */
    bool access(unsigned addr, int &row_num) {
        int tag;
        locate(addr, row_num, tag);
        list<int> &row = rows[row_num];

        for (auto it = row.begin(); it != row.end(); ++it) {
            if (*it == tag) {
                // Cache hit: move to MRU position (back)
                row.erase(it);
                row.push_back(tag);
                return true;
            }
        }
        // Cache miss: evict LRU block if row is full, then load new block
        if ((int)row.size() >= assoc) {
            row.pop_front();
        }
        row.push_back(tag);
        return false;
    }

    /*
        Perform a write (sw) to the cache using write-through with write-allocate.

        The block is always loaded or updated in the cache, evicting the LRU
        entry when the row is at capacity.

        @param addr Memory address being written
        @return The row number where the data is cached
    */
    int write(unsigned addr) {
        int row_num, tag;
        locate(addr, row_num, tag);
        list<int> &row = rows[row_num];

        for (auto it = row.begin(); it != row.end(); ++it) {
            if (*it == tag) {
                // Block already cached: update to MRU position
                row.erase(it);
                row.push_back(tag);
                return row_num;
            }
        }
        // Write-allocate: load block into cache
        if ((int)row.size() >= assoc) {
            row.pop_front();
        }
        row.push_back(tag);
        return row_num;
    }
};

/*
    Execute an E20 program from memory, logging cache events for lw and sw.

    For lw: checks L1; on a miss, checks L2 (when present); logs HIT or MISS
    for each cache consulted.
    For sw: uses write-through to update all caches and memory; logs SW for
    each cache.

    @param mem Memory array (modified in place by sw instructions)
    @param l1  Pointer to the L1 cache
    @param l2  Pointer to the L2 cache, or nullptr if only one cache is present
*/
void simulate(unsigned mem[], Cache *l1, Cache *l2) {
    unsigned regs[NUM_REGS] = {0};
    unsigned pc = 0;

    while (true) {
        unsigned instr = mem[pc & (MEM_SIZE - 1)];
        unsigned opcode = (instr >> 13) & 7;

        if (opcode == 0) {  // 3-register ops: add, sub, or, and, slt, jr
            unsigned reg_src_a = (instr >> 10) & 7;
            unsigned reg_src_b = (instr >> 7) & 7;
            unsigned reg_dst   = (instr >> 4) & 7;
            unsigned operation  = instr & 15;

            if (operation == 0) {         // add
                regs[reg_dst] = (regs[reg_src_a] + regs[reg_src_b]) & (REG_SIZE - 1);
            } else if (operation == 1) {  // sub
                regs[reg_dst] = (regs[reg_src_a] - regs[reg_src_b]) & (REG_SIZE - 1);
            } else if (operation == 2) {  // or
                regs[reg_dst] = (regs[reg_src_a] | regs[reg_src_b]) & (REG_SIZE - 1);
            } else if (operation == 3) {  // and
                regs[reg_dst] = (regs[reg_src_a] & regs[reg_src_b]) & (REG_SIZE - 1);
            } else if (operation == 4) {  // slt
                regs[reg_dst] = (regs[reg_src_a] < regs[reg_src_b]) ? 1 : 0;
            } else if (operation == 8) {  // jr
                pc = regs[reg_src_a];
                regs[0] = 0;
                continue;
            }
            regs[0] = 0;

        } else if (opcode == 1) {  // addi (also encodes movi)
            unsigned reg_src = (instr >> 10) & 7;
            unsigned reg_dst = (instr >> 7) & 7;
            int imm = instr & 127;
            if (imm >= 64) imm -= 128;
            regs[reg_dst] = (regs[reg_src] + imm) & (REG_SIZE - 1);
            regs[0] = 0;

        } else if (opcode == 2) {  // j imm13 (halt when jumping to self)
            unsigned imm = instr & (MEM_SIZE - 1);
            if (pc == imm) break;
            pc = imm;
            continue;

        } else if (opcode == 3) {  // jal imm13
            unsigned imm = instr & (MEM_SIZE - 1);
            regs[7] = (pc + 1) & (REG_SIZE - 1);
            regs[0] = 0;
            pc = imm;
            continue;

        } else if (opcode == 4) {  // lw regDst, imm(regAddr)
            unsigned reg_addr = (instr >> 10) & 7;
            unsigned reg_dst  = (instr >> 7) & 7;
            int imm = instr & 127;
            if (imm >= 64) imm -= 128;
            unsigned addr = (regs[reg_addr] + imm) & (MEM_SIZE - 1);
            regs[reg_dst] = mem[addr];
            regs[0] = 0;

            // Check L1; only check L2 on L1 miss
            int row;
            bool hit = l1->access(addr, row);
            if (hit) {
                print_log_entry("L1", "HIT", pc, addr, row);
            } else {
                print_log_entry("L1", "MISS", pc, addr, row);
                if (l2 != nullptr) {
                    int row2;
                    bool hit2 = l2->access(addr, row2);
                    print_log_entry("L2", hit2 ? "HIT" : "MISS", pc, addr, row2);
                }
            }

        } else if (opcode == 5) {  // sw regSrc, imm(regAddr)
            unsigned reg_addr = (instr >> 10) & 7;
            unsigned reg_src  = (instr >> 7) & 7;
            int imm = instr & 127;
            if (imm >= 64) imm -= 128;
            unsigned addr = (regs[reg_addr] + imm) & (MEM_SIZE - 1);
            mem[addr] = regs[reg_src];

            // Write-through: write to all caches and log each
            int row = l1->write(addr);
            print_log_entry("L1", "SW", pc, addr, row);
            if (l2 != nullptr) {
                int row2 = l2->write(addr);
                print_log_entry("L2", "SW", pc, addr, row2);
            }

        } else if (opcode == 6) {  // jeq regA, regB, imm7 (relative branch)
            unsigned reg_a = (instr >> 10) & 7;
            unsigned reg_b = (instr >> 7) & 7;
            int imm = instr & 127;
            if (imm >= 64) imm -= 128;
            if (regs[reg_a] == regs[reg_b]) {
                pc = (pc + 1 + imm) & (REG_SIZE - 1);
                continue;
            }

        } else if (opcode == 7) {  // slti regDst, regSrc, imm7
            unsigned reg_src = (instr >> 10) & 7;
            unsigned reg_dst = (instr >> 7) & 7;
            int imm = instr & 127;
            if (imm >= 64) imm -= 128;
            unsigned imm_u = (unsigned short)imm;
            regs[reg_dst] = (regs[reg_src] < imm_u) ? 1 : 0;
            regs[0] = 0;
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
    string cache_config;

    for (int i = 1; i < argc; i++) {
        string arg(argv[i]);
        if (arg.rfind("-", 0) == 0) {
            if (arg == "-h" || arg == "--help") {
                do_help = true;
            } else if (arg == "--cache") {
                i++;
                if (i >= argc)
                    arg_error = true;
                else
                    cache_config = argv[i];
            } else {
                arg_error = true;
            }
        } else {
            if (filename == nullptr)
                filename = argv[i];
            else
                arg_error = true;
        }
    }

    /* Display error message if appropriate */
    if (arg_error || do_help || filename == nullptr) {
        cerr << "usage " << argv[0] << " [-h] [--cache CACHE] filename" << endl << endl;
        cerr << "Simulate E20 cache" << endl << endl;
        cerr << "positional arguments:" << endl;
        cerr << "  filename    The file containing machine code, typically with .bin suffix" << endl << endl;
        cerr << "optional arguments:" << endl;
        cerr << "  -h, --help  show this help message and exit" << endl;
        cerr << "  --cache CACHE  Cache configuration: size,associativity,blocksize (for one" << endl;
        cerr << "                 cache) or" << endl;
        cerr << "                 size,associativity,blocksize,size,associativity,blocksize" << endl;
        cerr << "                 (for two caches)" << endl;
        return 1;
    }

    ifstream f(filename);
    if (!f.is_open()) {
        cerr << "Can't open file " << filename << endl;
        return 1;
    }

    unsigned mem[MEM_SIZE] = {0};
    load_machine_code(f, mem);

    /* Parse cache config and run simulation */
    if (cache_config.size() > 0) {
        vector<int> parts;
        size_t lastpos = 0;
        size_t pos;
        while ((pos = cache_config.find(",", lastpos)) != string::npos) {
            parts.push_back(stoi(cache_config.substr(lastpos, pos - lastpos)));
            lastpos = pos + 1;
        }
        parts.push_back(stoi(cache_config.substr(lastpos)));

        if (parts.size() == 3) {
            int L1size = parts[0], L1assoc = parts[1], L1blocksize = parts[2];
            int L1rows = L1size / (L1assoc * L1blocksize);
            print_cache_config("L1", L1size, L1assoc, L1blocksize, L1rows);
            Cache l1(L1size, L1assoc, L1blocksize);
            simulate(mem, &l1, nullptr);

        } else if (parts.size() == 6) {
            int L1size = parts[0], L1assoc = parts[1], L1blocksize = parts[2];
            int L2size = parts[3], L2assoc = parts[4], L2blocksize = parts[5];
            int L1rows = L1size / (L1assoc * L1blocksize);
            int L2rows = L2size / (L2assoc * L2blocksize);
            print_cache_config("L1", L1size, L1assoc, L1blocksize, L1rows);
            print_cache_config("L2", L2size, L2assoc, L2blocksize, L2rows);
            Cache l1(L1size, L1assoc, L1blocksize);
            Cache l2(L2size, L2assoc, L2blocksize);
            simulate(mem, &l1, &l2);

        } else {
            cerr << "Invalid cache config" << endl;
            return 1;
        }
    }

    return 0;
}
//ra0Eequ6ucie6Jei0koh6phishohm9
