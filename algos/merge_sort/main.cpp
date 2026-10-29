#include "../shared_funcs.h"

#include "mpi.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <string>
#include <vector>

#include <caliper/cali.h>
#include <caliper/cali-manager.h>
#include <adiak.hpp>

int main(int argc, char** argv) {
    MPI_Init(&argc, &argv);

    int rank = 0;
    int P = 0;
    MPI_Comm_rank(MPI_COMM_WORLD, &rank);
    MPI_Comm_size(MPI_COMM_WORLD, &P);
    MPI_Comm communicator = MPI_COMM_WORLD;

    // checks
    if (argc < 4) {
        if (rank == 0) {
            std::fprintf(stderr, "Usage: %s <N> <Type> <strong/weak>\n", argv[0]);
        }
        MPI_Finalize();
        return 1;
    }
    const int64_t N = static_cast<int64_t>(std::atoll(argv[1]));
    if (N <= 0) {
        if (rank == 0) {
            std::fprintf(stderr, "N must be positive\n");
        }
        MPI_Finalize();
        return 1;
    }
    if (N % P != 0) {
        if (rank == 0) {
            std::fprintf(stderr, "N (%lld) must be divisible by P (%d)\n",
                         static_cast<long long>(N), P);
        }
        MPI_Finalize();
        return 1;
    }
    const std::string type = argv[2];
    if (type != "Sorted" && type != "ReverseSorted" && type != "Random" && type != "1_perc_perturbed") {
        if (rank == 0) {
            std::fprintf(stderr, "type not valid, please pick Sorted, ReverseSorted, Random or 1_perc_perturbed\n");
        }
        MPI_Finalize();
        return 1;
    }
    const std::string scalability = argv[3];
    if (scalability != "weak" && scalability != "strong") {
        if (rank == 0) {
            std::fprintf(stderr, "scalability argument not valid, please pick weak or strong\n");
        }
        MPI_Finalize();
        return 1;
    }
    if ((P & (P - 1)) != 0) {
        if (rank == 0) {
            std::fprintf(stderr, "P (%d) must be a power of 2\n", P);
        }
        MPI_Finalize();
        return 1;
    }
    if (rank == 0) {
        std::printf("N: %lld, P: %d, type: %s\n", static_cast<long long>(N), P, type.c_str());
    }

    // cali && adiak setup
    cali::ConfigManager mgr;
    mgr.start();

    adiak::init(&communicator);
    adiak::launchdate();
    adiak::libraries();
    adiak::cmdline();
    adiak::clustername();
    adiak::value("algorithm", "merge");
    adiak::value("programming_model", "mpi");
    adiak::value("data_type", "int");
    adiak::value("size_of_data_type", sizeof(int32_t));
    adiak::value("input_size", N);
    adiak::value("input_type", type);
    adiak::value("num_procs", P);
    adiak::value("scalability", scalability);
    adiak::value("group_num", 19);
    adiak::value("implementation_source", "handwritten");

    CALI_MARK_BEGIN("main");

    // set up local
    const int64_t local_size = N / P; // i.e. block_size

    // shared data gen
    CALI_MARK_BEGIN("data_init_runtime");
    std::vector<int32_t> local_data = initialize_data(static_cast<int32_t>(local_size),
                                                      static_cast<int32_t>(N), rank, type);
    CALI_MARK_END("data_init_runtime");

    CALI_MARK_BEGIN("sort");

    CALI_MARK_BEGIN("comm");
    CALI_MARK_BEGIN("comm_small");
    MPI_Barrier(MPI_COMM_WORLD); // sync
    CALI_MARK_END("comm_small");
    CALI_MARK_END("comm");

    CALI_MARK_BEGIN("comp");
    CALI_MARK_BEGIN("comp_large");
    // local sort
    std::sort(local_data.begin(), local_data.end());
    CALI_MARK_END("comp_large");
    CALI_MARK_END("comp");
    int64_t current_size = local_size;

    // merge
    for (int64_t i = 1; i < P; i *= 2) {
        // receiver
        if (rank % (2*i) == 0) {
            int64_t sender_rank = rank + i;
            CALI_MARK_BEGIN("comp");
            CALI_MARK_BEGIN("comp_large");
            std::vector<int32_t> received_data(current_size);
            std::vector<int32_t> output_data(2 * current_size);
            CALI_MARK_END("comp_large");
            CALI_MARK_END("comp");

            CALI_MARK_BEGIN("comm");
            CALI_MARK_BEGIN("comm_large");
            MPI_Recv(received_data.data(), current_size, MPI_INT32_T,
                     sender_rank, 0, MPI_COMM_WORLD, MPI_STATUS_IGNORE);
            CALI_MARK_END("comm_large");
            CALI_MARK_END("comm");

            CALI_MARK_BEGIN("comp");
            CALI_MARK_BEGIN("comp_large");
            std::merge(local_data.begin(), local_data.end(),
                       received_data.begin(), received_data.end(),
                       output_data.begin());
            local_data.swap(output_data);
            CALI_MARK_END("comp_large");
            CALI_MARK_END("comp");
            current_size = current_size * 2;
        } else {
            // sender
            int64_t receiver_rank = rank - i;
            CALI_MARK_BEGIN("comm");
            CALI_MARK_BEGIN("comm_large");
            MPI_Send(local_data.data(), current_size, MPI_INT32_T,
                     receiver_rank, 0, MPI_COMM_WORLD);
            CALI_MARK_END("comm_large");
            CALI_MARK_END("comm");
            break;
        }
    }
    CALI_MARK_END("sort");

    // correctness check
    CALI_MARK_BEGIN("correctness_check");
    if (rank == 0) {
        int64_t amt_mistakes = 0;
        for (size_t i = 0; i + 1 < local_data.size(); i++) {
            if (local_data[i] > local_data[i+1]) {
                amt_mistakes++;
            }
        }
        if (amt_mistakes == 0 && static_cast<int64_t>(local_data.size()) == N) {
            std::printf("PASS\n");
        } else {
            std::printf("FAIL: %lld mistakes, %zu of %lld elements\n",
                        static_cast<long long>(amt_mistakes), local_data.size(), static_cast<long long>(N));
        }
    }
    CALI_MARK_END("correctness_check");

    // end
    CALI_MARK_END("main");
    mgr.stop();
    mgr.flush();
    adiak::fini();
    MPI_Finalize();
    return 0;
}
