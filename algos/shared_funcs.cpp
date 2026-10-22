#include "shared_funcs.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <limits>

#include <caliper/cali.h>

// splitmix64 RNG
static inline uint64_t splitmix64(uint64_t x) {
    x += 0x9E3779B97F4A7C15ULL;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ULL;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBULL;
    return x ^ (x >> 31);
}

// Returns true if all command-line arguments are valid.
bool validate_input(
    int argc,
    char** argv,
    int P,
    int rank,
    int32_t& N,
    std::string& type,
    std::string& scalability
) {
    if (argc != 4) {
        if (rank == 0) {
            std::fprintf(stderr, "Usage: %s <N> <Type> <strong/weak>\n", argv[0]);
        }
        return false;
    }

    N = static_cast<int32_t>(std::atoll(argv[1]));
    if (N <= 0) {
        if (rank == 0) {
            std::fprintf(stderr, "N must be positive\n");
        }
        return false;
    }

    if (N % P != 0) {
        if (rank == 0) {
            std::fprintf(stderr, "N (%d) must be divisible by P (%d)\n", N, P);
        }
        return false;
    }

    type = argv[2];
    if (type != "Sorted" && type != "ReverseSorted" &&
        type != "Random" && type != "1_perc_perturbed") {
        if (rank == 0) {
            std::fprintf(stderr,
                "Type not valid, please pick Sorted, ReverseSorted, "
                "Random or 1_perc_perturbed\n");
        }
        return false;
    }

    scalability = argv[3];
    if (scalability != "weak" && scalability != "strong") {
        if (rank == 0) {
            std::fprintf(stderr,
                "Scalability argument not valid, please pick weak or strong\n");
        }
        return false;
    }

    if ((P & (P - 1)) != 0) {
        if (rank == 0) {
            std::fprintf(stderr, "P (%d) must be a power of 2\n", P);
        }
        return false;
    }

    if (rank == 0) {
        std::printf("N: %d, P: %d, type: %s\n", N, P, type.c_str());
    }

    return true;
}


std::vector<int32_t> initialize_data(
    int32_t local_n,
    int32_t N,
    int rank,
    const std::string& type
) {
    std::vector<int32_t> local_data(local_n);
    const int64_t local_start = static_cast<int64_t>(rank) * local_n;
    const int64_t local_size = local_n;
    const uint64_t seed = 49;

    if (type == "Sorted") {
        // 0, 1, 2, 3, ...
        for (int64_t i = 0; i < local_size; i++) {
            local_data[i] = static_cast<int32_t>(local_start + i);
        }
    } else if (type == "ReverseSorted") {
        // N - 1, N - 2, ..., 0
        for (int64_t i = 0; i < local_size; i++) {
            int64_t global_index = local_start + i;
            local_data[i] = static_cast<int32_t>(N - 1LL - global_index);
        }
    } else if (type == "Random") {
        for (int64_t i = 0; i < local_size; i++) {
            uint64_t r = splitmix64((seed << 32) | static_cast<uint64_t>(local_start + i));
            local_data[i] = static_cast<int32_t>(r >> 33); // 0 .. 2^31-1
        }
    } else if (type == "1_perc_perturbed") {
        for (int64_t i = 0; i < local_size; i++) {
            uint64_t r = splitmix64((seed << 32) | static_cast<uint64_t>(local_start + i));

            if (r % 100 == 0) {
                local_data[i] = static_cast<int32_t>((r / 100) % N);
            } else {
                local_data[i] = static_cast<int32_t>(local_start + i);
            }
        }
    }

    return local_data;
}

// bool validate_input(
//     int argc,
//     char** argv,
//     int P,
//     int rank,
//     int32_t& N,
//     std::string& type,
//     std::string& scalability
// ) {
//     if (argc != 3) {
//         if (rank == 0) {
//             std::fprintf(stderr, "Usage: %s <N> <Type>\n", argv[0]);
//         }
//         return false;
//     }

//     type = argv[2];

//     if (type != "Sorted" &&
//         type != "ReverseSorted" &&
//         type != "Random" &&
//         type != "1_perc_perturbed") {
//         if (rank == 0) {
//             std::fprintf(
//                 stderr,
//                 "Type must be Sorted, ReverseSorted, "
//                 "Random or 1_perc_perturbed\n"
//             );
//         }
//         return false;
//     }


//     N = static_cast<int32_t>(parsed_N);

//     if (N % P != 0) {
//         if (rank == 0) {
//             std::fprintf(
//                 stderr,
//                 "N (%d) must be divisible by P (%d)\n",
//                 N, P
//             );
//         }
//         return false;
//     }

//     return true;
// }

// std::vector<int32_t> initialize_data(
//     int32_t local_n,
//     int32_t N,
//     int rank,
//     const std::string& type
// ) {
//     std::vector<int32_t> local_data(static_cast<size_t>(local_n));

//     const int32_t start = static_cast<int32_t>(rank) * local_n;

//     if (type == "Random") {
//         // Generate random values.
//         std::mt19937_64 gen(12345 + rank);
//         std::uniform_int_distribution<int32_t> dist(
//             0, std::numeric_limits<int32_t>::max()
//         );

//         for (int32_t i = 0; i < local_n; ++i) {
//             local_data[i] = dist(gen);
//         }
//     } else {
//         // Generate sorted or reverse-sorted values.
//         for (int32_t i = 0; i < local_n; ++i) {
//             const int32_t global_index = start + i;

//             if (type == "ReverseSorted") {
//                 local_data[i] = N - 1 - global_index;
//             } else {
//                 local_data[i] = global_index;
//             }
//         }

//         // Randomly swap elements to perturb approximately 1% of the data.
//         if (type == "1_perc_perturbed" && local_n > 1) {
//             std::mt19937_64 gen(12345 + rank);
//             std::uniform_int_distribution<int32_t> dist(0, local_n - 1);

//             const int32_t num_swaps = std::max<int32_t>(1, local_n / 100);

//             for (int32_t i = 0; i < num_swaps; ++i) {
//                 const int32_t first = dist(gen);
//                 const int32_t second = dist(gen);

//                 std::swap(local_data[first], local_data[second]);
//             }
//         }

        
//     }

//     return local_data;
// }