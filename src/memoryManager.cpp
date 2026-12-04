#include "iostream"
#include "config.h"

Config config;

uint64_t total_memory = config.maxOverallMem;
uint64_t used_memory = 0;
uint64_t free_memory = total_memory - used_memory;
int page_in = 0;
int page_out = 0;

void paging_algorithm() {
    return;
}

