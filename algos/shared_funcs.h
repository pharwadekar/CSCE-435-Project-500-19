#ifndef DATA_INIT_H
#define DATA_INIT_H

#include <cstdint>
#include <string>
#include <vector>

bool validate_input(
    int argc,
    char** argv,
    int P,
    int rank,
    int32_t& N,
    std::string& type,
    std::string& scalability
);

std::vector<int32_t> initialize_data(
    int32_t local_n,
    int32_t N,
    int rank,
    const std::string& type
);

#endif