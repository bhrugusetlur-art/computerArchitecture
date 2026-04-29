#include <iostream>
#include <fstream>
#include <vector>
#include <cstdint>
using namespace std;

// memory cells
uint16_t* mem = new uint16_t[8192]();

// registers
uint16_t* reg = new uint16_t[8]();

// op code functions
