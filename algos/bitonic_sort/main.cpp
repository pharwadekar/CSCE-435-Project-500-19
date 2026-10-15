#include "mpi.h"
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include <caliper/cali.h>
#include <caliper/cali-manager.h>
#include <adiak.hpp>

int main(int argc, char** argv) {
    MPI_Init(&argc, &argv);

    int rank = 0;
    int num_procs = 0;
    const int seed = 49;
    MPI_Comm_rank(MPI_COMM_WORLD, &rank);
    MPI_Comm_size(MPI_COMM_WORLD, &num_procs);

    if (argc < 3 || argc > 4) {
        if (rank == 0) {
            std::fprintf(stderr, "Usage: %s <N> <Type> [strong|weak]\n", argv[0]);
        }
        MPI_Finalize();
        return 1;
    }

    const int64_t input_size = std::atoll(argv[1]);
    const std::string type = argv[2];
    const std::string scalability = argc == 4 ? argv[3] : "strong";
    std::string error;
    if (input_size <= 0 || input_size > INT32_MAX) {
        error = "N must be between 1 and INT32_MAX";
    } else if ((num_procs & (num_procs - 1)) != 0) {
        error = "The number of MPI ranks must be a power of two";
    } else if (input_size % num_procs != 0) {
        error = "N must be divisible by the number of MPI ranks";
    } else if (type != "Sorted" && type != "ReverseSorted" &&
               type != "Random" && type != "1_perc_perturbed") {
        error = "Type must be Sorted, ReverseSorted, Random or 1_perc_perturbed";
    } else if (scalability != "strong" && scalability != "weak") {
        error = "Scalability must be strong or weak";
    }
    if (!error.empty()) {
        if (rank == 0) {
            std::fprintf(stderr, "%s\n", error.c_str());
        }
        MPI_Finalize();
        return 1;
    }

    cali::ConfigManager mgr;
    mgr.start();
    MPI_Comm communicator = MPI_COMM_WORLD;
    adiak::init(&communicator);
    adiak::launchdate();
    adiak::libraries();
    adiak::cmdline();
    adiak::clustername();
    adiak::value("algorithm", "bitonic");
    adiak::value("programming_model", "mpi");
    adiak::value("data_type", "int");
    adiak::value("size_of_data_type", sizeof(int32_t));
    adiak::value("input_size", input_size);
    adiak::value("input_type", type);
    adiak::value("num_procs", num_procs);
    adiak::value("scalability", scalability);
    adiak::value("group_num", 19);
    adiak::value("implementation_source", "ai");

    CALI_MARK_BEGIN("main");
    CALI_MARK_BEGIN("data_init_runtime");
    const int local_size = static_cast<int>(input_size / num_procs);
    const int64_t local_start = static_cast<int64_t>(rank) * local_size;
    std::vector<int32_t> local_data(local_size);
    std::vector<int32_t> received_data(local_size);
    std::vector<int32_t> merged_data(2 * static_cast<size_t>(local_size));
    std::vector<int32_t> boundaries(2 * static_cast<size_t>(num_procs));

    if (type == "Random") {
        std::srand(seed + rank);
        for (int index = 0; index < local_size; ++index) {
            local_data[index] = std::rand();
        }
    } else {
        for (int index = 0; index < local_size; ++index) {
            const int64_t global_index = local_start + index;
            local_data[index] = static_cast<int32_t>(
                type == "ReverseSorted" ? input_size - 1 - global_index : global_index);
        }
        if (type == "1_perc_perturbed") {
            std::srand(seed + rank);
            for (int index = 0; index < std::max(1, local_size / 100); ++index) {
                std::swap(local_data[std::rand() % local_size],
                          local_data[std::rand() % local_size]);
            }
        }
    }
    CALI_MARK_END("data_init_runtime");

    CALI_MARK_BEGIN("comm");
    CALI_MARK_BEGIN("comm_small");
    MPI_Barrier(MPI_COMM_WORLD);
    CALI_MARK_END("comm_small");
    CALI_MARK_END("comm");

    CALI_MARK_BEGIN("comp");
    CALI_MARK_BEGIN("comp_large");
    std::sort(local_data.begin(), local_data.end());
    CALI_MARK_END("comp_large");
    CALI_MARK_END("comp");

    int dimensions = 0;
    for (int processes = num_procs; processes > 1; processes /= 2) {
        ++dimensions;
    }

    for (int stage = 0; stage < dimensions; ++stage) {
        for (int step = stage; step >= 0; --step) {
            CALI_MARK_BEGIN("comp");
            CALI_MARK_BEGIN("comp_small");
            const int partner = rank ^ (1 << step);
            const int stage_bit = (rank >> (stage + 1)) & 1;
            const int step_bit = (rank >> step) & 1;
            const bool keep_lower = stage_bit == step_bit;
            CALI_MARK_END("comp_small");
            CALI_MARK_END("comp");

            CALI_MARK_BEGIN("comm");
            CALI_MARK_BEGIN("comm_large");
            MPI_Sendrecv(local_data.data(), local_size, MPI_INT32_T, partner, 0,
                         received_data.data(), local_size, MPI_INT32_T, partner, 0,
                         MPI_COMM_WORLD, MPI_STATUS_IGNORE);
            CALI_MARK_END("comm_large");
            CALI_MARK_END("comm");

            CALI_MARK_BEGIN("comp");
            CALI_MARK_BEGIN("comp_large");
            std::merge(local_data.begin(), local_data.end(),
                       received_data.begin(), received_data.end(), merged_data.begin());
            if (keep_lower) {
                std::copy(merged_data.begin(), merged_data.begin() + local_size,
                          local_data.begin());
            } else {
                std::copy(merged_data.begin() + local_size, merged_data.end(),
                          local_data.begin());
            }
            CALI_MARK_END("comp_large");
            CALI_MARK_END("comp");
        }
    }

    CALI_MARK_BEGIN("correctness_check");
    int local_correct = std::is_sorted(local_data.begin(), local_data.end());
    const int32_t local_bounds[2] = {local_data.front(), local_data.back()};
    CALI_MARK_END("correctness_check");

    CALI_MARK_BEGIN("comm");
    CALI_MARK_BEGIN("comm_small");
    MPI_Allgather(local_bounds, 2, MPI_INT32_T, boundaries.data(), 2,
                  MPI_INT32_T, MPI_COMM_WORLD);
    CALI_MARK_END("comm_small");
    CALI_MARK_END("comm");

    CALI_MARK_BEGIN("correctness_check");
    for (int process = 1; process < num_procs; ++process) {
        if (boundaries[2 * static_cast<size_t>(process) - 1] >
            boundaries[2 * static_cast<size_t>(process)]) {
            local_correct = 0;
        }
    }
    CALI_MARK_END("correctness_check");

    int global_correct = 0;
    CALI_MARK_BEGIN("comm");
    CALI_MARK_BEGIN("comm_small");
    MPI_Allreduce(&local_correct, &global_correct, 1, MPI_INT, MPI_LAND, MPI_COMM_WORLD);
    CALI_MARK_END("comm_small");
    CALI_MARK_END("comm");
    CALI_MARK_END("main");

    if (rank == 0) {
        std::printf("N: %lld, P: %d, type: %s\n%s\n",
                    static_cast<long long>(input_size), num_procs, type.c_str(),
                    global_correct ? "PASS" : "FAIL");
    }
    mgr.stop();
    mgr.flush();
    adiak::fini();
    MPI_Finalize();
    return global_correct ? 0 : 1;
}
