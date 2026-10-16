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

static inline int get_digit(int32_t val, int pass) {
    return (static_cast<uint32_t>(val) >> (pass * 8)) & 0xFF;
}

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
    } 
    else if ((num_procs & (num_procs - 1)) != 0) {
        error = "The number of MPI ranks must be a power of two";
    } 
    else if (input_size % num_procs != 0) {
        error = "N must be divisible by the number of MPI ranks";
    } 
    else if (type != "Sorted" && type != "ReverseSorted" && type != "Random" && type != "1_perc_perturbed") {
        error = "Type must be Sorted, ReverseSorted, Random or 1_perc_perturbed";
    } 
    else if (scalability != "strong" && scalability != "weak") {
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
    adiak::value("algorithm", "radix");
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
    const int local_size = input_size / num_procs;
    const int64_t local_start = static_cast<int64_t>(rank) * local_size;
    std::vector<int32_t> local_data(local_size);
    std::vector<int32_t> boundaries(2 * num_procs);

    if (type == "Random") {
        std::srand(seed + rank);
        for (int index = 0; index < local_size; ++index) {
            local_data[index] = std::rand();
        }
    } else {
        for (int index = 0; index < local_size; ++index) {
            const int64_t global_index = local_start + index;
            local_data[index] = (type == "ReverseSorted" ? input_size - 1 - global_index : global_index);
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

    const int RADIX = 256;
    for (int pass = 0; pass < 4; ++pass) {
        //local counting
        CALI_MARK_BEGIN("comp");
        CALI_MARK_BEGIN("comp_large");

        std::vector<int> local_counts(RADIX, 0);
        for (int i = 0; i < local_size; ++i) {
            local_counts[get_digit(local_data[i], pass)]++;
        }

        CALI_MARK_END("comp_large");
        CALI_MARK_END("comp");

        //share digit counts across all ranks
        CALI_MARK_BEGIN("comm");
        CALI_MARK_BEGIN("comm_small");
        std::vector<int> all_counts(num_procs * RADIX);
        MPI_Allgather(local_counts.data(), RADIX, MPI_INT,
                      all_counts.data(), RADIX, MPI_INT, MPI_COMM_WORLD);
        CALI_MARK_END("comm_small");
        CALI_MARK_END("comm");

        //compute global offsets and starting positions
        CALI_MARK_BEGIN("comp");
        CALI_MARK_BEGIN("comp_small");
        std::vector<int64_t> global_digit_totals(RADIX, 0);
        for (int d = 0; d < RADIX; ++d) {
            for (int p = 0; p < num_procs; ++p) {
                global_digit_totals[d] += all_counts[p * RADIX + d];
            }
        }
        std::vector<int64_t> digit_offsets(RADIX, 0);
        int64_t running_total = 0;
        for (int d = 0; d < RADIX; ++d) {
            digit_offsets[d] = running_total;
            running_total += global_digit_totals[d];
        }

        std::vector<int64_t> start_pos(RADIX, 0);
        for (int d = 0; d < RADIX; ++d) {
            int64_t rank_offset = 0;
            for (int p = 0; p < rank; ++p) {
                rank_offset += all_counts[p * RADIX + d];
            }
            start_pos[d] = digit_offsets[d] + rank_offset;
        }
        CALI_MARK_END("comp_small");
        CALI_MARK_END("comp");

        //connect local elements to destinations
        CALI_MARK_BEGIN("comp");
        CALI_MARK_BEGIN("comp_large");
        std::vector<int> send_counts(num_procs, 0);
        std::vector<int> target_ranks(local_size);
        std::vector<int32_t> target_positions(local_size);

        std::vector<int64_t> current_start_pos = start_pos;
        for (int i = 0; i < local_size; ++i) {
            int d = get_digit(local_data[i], pass);
            int64_t pos = current_start_pos[d]++;
            int dest = pos / local_size;
            target_ranks[i] = dest;
            target_positions[i] = pos;
            send_counts[dest]++;
        }

        std::vector<int> send_displs(num_procs, 0);
        for (int p = 1; p < num_procs; ++p) {
            send_displs[p] = send_displs[p - 1] + send_counts[p - 1];
        }

        std::vector<int> current_offset = send_displs;
        std::vector<int32_t> send_elements(local_size);
        std::vector<int32_t> send_positions(local_size);

        for (int i = 0; i < local_size; ++i) {
            int dest = target_ranks[i];
            int idx = current_offset[dest]++;
            send_elements[idx] = local_data[i];
            send_positions[idx] = target_positions[i];
        }
        CALI_MARK_END("comp_large");
        CALI_MARK_END("comp");

        CALI_MARK_BEGIN("comm");
        CALI_MARK_BEGIN("comm_small");

        std::vector<int> recv_counts(num_procs, 0);
        MPI_Alltoall(send_counts.data(), 1, MPI_INT, recv_counts.data(), 1, MPI_INT, MPI_COMM_WORLD);

        std::vector<int> recv_displs(num_procs, 0);
        for (int p = 1; p < num_procs; ++p) {
            recv_displs[p] = recv_displs[p - 1] + recv_counts[p - 1];
        }
        CALI_MARK_END("comm_small");
        CALI_MARK_END("comm");

        CALI_MARK_BEGIN("comm");
        CALI_MARK_BEGIN("comm_large");
        std::vector<int32_t> recv_elements(local_size);
        std::vector<int32_t> recv_positions(local_size);

        MPI_Alltoallv(send_elements.data(), send_counts.data(), send_displs.data(), MPI_INT32_T, 
                      recv_elements.data(), recv_counts.data(), recv_displs.data(), MPI_INT32_T, MPI_COMM_WORLD);

        MPI_Alltoallv(send_positions.data(), send_counts.data(), send_displs.data(), MPI_INT32_T,
                      recv_positions.data(), recv_counts.data(), recv_displs.data(), MPI_INT32_T, MPI_COMM_WORLD);

        CALI_MARK_END("comm_large");
        CALI_MARK_END("comm");

        //put received elements into local_data
        CALI_MARK_BEGIN("comp");
        CALI_MARK_BEGIN("comp_large");
        const int64_t rank_offset = static_cast<int64_t>(rank) * local_size;
        for (int i = 0; i < local_size; ++i) {
            int local_idx = recv_positions[i] - rank_offset;
            local_data[local_idx] = recv_elements[i];
        }
        CALI_MARK_END("comp_large");
        CALI_MARK_END("comp");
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
        if (boundaries[2 * process - 1] > boundaries[2 * process]) {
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
