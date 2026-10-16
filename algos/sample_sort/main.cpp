#include "mpi.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <limits>
#include <random>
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

    // ----- Validate input -----
    if (argc != 3) {
        if (rank == 0) {
            std::fprintf(stderr, "Usage: %s <N> <Type>\n", argv[0]);
        }
        MPI_Finalize();
        return 1;
    }
    const std::string type = argv[2];
    if (type != "Sorted" && type != "ReverseSorted" && type != "Random" && type != "1_perc_perturbed") {
        if (rank == 0) {
            std::fprintf(stderr,
                        "Type must be Sorted, ReverseSorted, "
                        "Random or 1_perc_perturbed\n");
        }
        MPI_Finalize();
        return 1;
    }

    const int64_t N = static_cast<int64_t>(std::atoll(argv[1]));
    if (N < 0) {
        if (rank == 0) {
            std::fprintf(stderr, "N must be non-negative\n");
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

    // Distribute N elements evenly
    const int local_n = N / P;

    // ----- Caliper and Adiak setup -----
    cali::ConfigManager mgr;
    mgr.start();

    const char* algorithm = "sample_sort";
    const char* programming_model = "mpi";
    const char* data_type = "int64_t";
    const char* input_type = "Random";
    const char* scalability = "strong";
    const char* implementation_source = "ai";

    const int size_of_data_type = sizeof(int64_t);
    const int64_t input_size = N;
    const int num_procs = P;
    const int group_number = 19;  

    adiak::init(nullptr);
    adiak::launchdate();
    adiak::libraries();
    adiak::cmdline();
    adiak::clustername();

    adiak::value("algorithm", algorithm);
    adiak::value("programming_model", programming_model);
    adiak::value("data_type", data_type);
    adiak::value("size_of_data_type", size_of_data_type);
    adiak::value("input_size", input_size);
    adiak::value("input_type", input_type);
    adiak::value("num_procs", num_procs);
    adiak::value("scalability", scalability);
    adiak::value("group_num", group_number);
    adiak::value("implementation_source", implementation_source);

    CALI_MARK_BEGIN("main");

    // ============================================================
    // data_init_runtime
    // ============================================================
    std::vector<int64_t> local_data(static_cast<size_t>(local_n));
    
    const int64_t start = static_cast<int64_t>(rank) * local_n;

    CALI_MARK_BEGIN("data_init_runtime");


    if (type == "Random") {
        // Generate random values.
        std::mt19937_64 gen(12345 + rank);
        std::uniform_int_distribution<int64_t> dist(
            0, std::numeric_limits<int64_t>::max()
        );

        for (int64_t i = 0; i < local_n; ++i) {
            local_data[i] = dist(gen);
        }
    } else {
        // Generate sorted or reverse-sorted values.
        for (int64_t i = 0; i < local_n; ++i) {
            const int64_t global_index = start + i;

            if (type == "ReverseSorted") {
                local_data[i] = N - 1 - global_index;
            } else {
                local_data[i] = global_index;
            }
        }

        // Randomly swap elements to perturb approximately 1% of the data.
        if (type == "1_perc_perturbed" && local_n > 1) {
            std::mt19937_64 gen(12345 + rank);
            std::uniform_int_distribution<int64_t> dist(0, local_n - 1);

            const int64_t num_swaps = std::max<int64_t>(1, local_n / 100);

            for (int64_t i = 0; i < num_swaps; ++i) {
                const int64_t first = dist(gen);
                const int64_t second = dist(gen);

                std::swap(local_data[first], local_data[second]);
            }
        }
    }

    CALI_MARK_END("data_init_runtime");

    // ============================================================
    // comp: Sort local input before sampling
    // ============================================================
    CALI_MARK_BEGIN("comp");
    CALI_MARK_BEGIN("comp_large");
    std::sort(local_data.begin(), local_data.end());
    CALI_MARK_END("comp_large");
    CALI_MARK_END("comp");

    // ============================================================
    // Sample selection and pivot generation
    // - We select P-1 samples per rank, so a total of P*(P-1) samples across all ranks
    // - The master rank selects P-1 pivots out of the P*(P-1) samples 
    // ============================================================
    const int samples_per_rank = P - 1;

    std::vector<int64_t> local_samples(static_cast<size_t>(samples_per_rank));

    CALI_MARK_BEGIN("comp");
    CALI_MARK_BEGIN("comp_small");
    {
        // Choose P-1 approximately evenly spaced samples.
        for (int i = 0; i < samples_per_rank; ++i) {
            int index = static_cast<int>((static_cast<int64_t>(i + 1) * local_n) / P);

            if (index >= local_n) {
                index = local_n - 1;
            }

            local_samples[i] = local_data[index];
        }
    }
    CALI_MARK_END("comp_small");
    CALI_MARK_END("comp");

    // Gather samples on rank 0.
    std::vector<int64_t> all_samples;

    if (rank == 0) {
        all_samples.resize(
            static_cast<size_t>(P) * samples_per_rank
        );
    }

    CALI_MARK_BEGIN("comm");
    CALI_MARK_BEGIN("comm_small");
    MPI_Gather(
        local_samples.data(),
        samples_per_rank,
        MPI_INT64_T,
        rank == 0 ? all_samples.data() : nullptr,
        samples_per_rank,
        MPI_INT64_T,
        0,
        MPI_COMM_WORLD
    );
    CALI_MARK_END("comm_small");
    CALI_MARK_END("comm");

    // Rank 0 sorts samples and selects splitters.
    std::vector<int64_t> pivots(
        static_cast<size_t>(samples_per_rank)
    );

    CALI_MARK_BEGIN("comp");
    CALI_MARK_BEGIN("comp_small");
    {
        if (rank == 0) {
            std::sort(all_samples.begin(), all_samples.end());

            for (int i = 0; i < samples_per_rank; ++i) {
                size_t index =
                    (static_cast<size_t>(i + 1) *
                     all_samples.size()) / P;

                if (index >= all_samples.size()) {
                    index = all_samples.size() - 1;
                }

                pivots[i] = all_samples[index];
            }
        }
    }
    CALI_MARK_END("comp_small");
    CALI_MARK_END("comp");

    // Broadcast pivots to every rank.
    CALI_MARK_BEGIN("comm");
    CALI_MARK_BEGIN("comm_small");
    MPI_Bcast(
        pivots.data(),
        samples_per_rank,
        MPI_INT64_T,
        0,
        MPI_COMM_WORLD
    );
    CALI_MARK_END("comm_small");
    CALI_MARK_END("comm");

    // ============================================================
    // comp: Partition local data into buckets
    // ============================================================
    std::vector<std::vector<int64_t>> buckets(
        static_cast<size_t>(P)
    );

    std::vector<int> send_counts(static_cast<size_t>(P), 0);
    std::vector<int> send_displs(static_cast<size_t>(P), 0);
    std::vector<int64_t> send_data;
    send_data.reserve(static_cast<size_t>(local_n));

    CALI_MARK_BEGIN("comp");
    CALI_MARK_BEGIN("comp_large");
    {
        // upper_bound places values equal to a pivot in the
        // bucket immediately after that pivot.
        for (int64_t value : local_data) {
            int bucket = static_cast<int>(
                std::upper_bound(
                    pivots.begin(), pivots.end(), value
                ) - pivots.begin()
            );

            buckets[bucket].push_back(value);
        }

        // Flatten buckets into a contiguous send buffer.
        for (int i = 0; i < P; ++i) {
            send_counts[i] =
                static_cast<int>(buckets[i].size());

            send_displs[i] =
                static_cast<int>(send_data.size());

            send_data.insert(
                send_data.end(),
                buckets[i].begin(),
                buckets[i].end()
            );
        }
    }
    CALI_MARK_END("comp_large");
    CALI_MARK_END("comp");

    // ============================================================
    // comm: Exchange bucket sizes
    // ============================================================
    std::vector<int> recv_counts(static_cast<size_t>(P), 0);
    std::vector<int> recv_displs(static_cast<size_t>(P), 0);

    CALI_MARK_BEGIN("comm");
    CALI_MARK_BEGIN("comm_small");
    MPI_Alltoall(
        send_counts.data(),
        1,
        MPI_INT,
        recv_counts.data(),
        1,
        MPI_INT,
        MPI_COMM_WORLD
    );
    CALI_MARK_END("comm_small");
    CALI_MARK_END("comm");

    // Compute receive displacements and total receive size.
    int recv_total = 0;

    for (int i = 0; i < P; ++i) {
        recv_displs[i] = recv_total;
        recv_total += recv_counts[i];
    }

    std::vector<int64_t> received(
        static_cast<size_t>(recv_total)
    );

    // ============================================================
    // comm: Exchange bucket contents
    // ============================================================
    CALI_MARK_BEGIN("comm");
    CALI_MARK_BEGIN("comm_large");
    MPI_Alltoallv(
        send_data.data(),
        send_counts.data(),
        send_displs.data(),
        MPI_INT64_T,
        received.data(),
        recv_counts.data(),
        recv_displs.data(),
        MPI_INT64_T,
        MPI_COMM_WORLD
    );
    CALI_MARK_END("comm_large");
    CALI_MARK_END("comm");

    // ============================================================
    // comp: Sort the bucket received by this rank
    // ============================================================
    CALI_MARK_BEGIN("comp");
    CALI_MARK_BEGIN("comp_large");
    std::sort(received.begin(), received.end());
    CALI_MARK_END("comp_large");
    CALI_MARK_END("comp");

    // ============================================================
    // Collect rank boundary information for correctness checking
    // ============================================================
    const int64_t local_min = received.empty()
        ? std::numeric_limits<int64_t>::max()
        : received.front();

    const int64_t local_max = received.empty()
        ? std::numeric_limits<int64_t>::min()
        : received.back();

    const int64_t local_count =
        static_cast<int64_t>(received.size());

    std::vector<int64_t> all_mins(static_cast<size_t>(P));
    std::vector<int64_t> all_maxs(static_cast<size_t>(P));
    std::vector<int64_t> all_counts(static_cast<size_t>(P));

    CALI_MARK_BEGIN("comm");
    CALI_MARK_BEGIN("comm_small");

    MPI_Allgather(
        &local_min, 1, MPI_INT64_T,
        all_mins.data(), 1, MPI_INT64_T,
        MPI_COMM_WORLD
    );

    MPI_Allgather(
        &local_max, 1, MPI_INT64_T,
        all_maxs.data(), 1, MPI_INT64_T,
        MPI_COMM_WORLD
    );

    MPI_Allgather(
        &local_count, 1, MPI_INT64_T,
        all_counts.data(), 1, MPI_INT64_T,
        MPI_COMM_WORLD
    );

    CALI_MARK_END("comm_small");
    CALI_MARK_END("comm");

    // ============================================================
    // correctness_check: Local order and global rank boundaries
    // ============================================================
    int local_correct = 1;

    CALI_MARK_BEGIN("correctness_check");
    {
        // Check local sorted order.
        for (size_t i = 1; i < received.size(); ++i) {
            if (received[i - 1] > received[i]) {
                local_correct = 0;
                break;
            }
        }

        // Check ordering across all nonempty ranks.
        int64_t previous_max = 0;
        bool have_previous = false;

        for (int r = 0; r < P; ++r) {
            if (all_counts[r] == 0) {
                continue;
            }

            if (have_previous && previous_max > all_mins[r]) {
                local_correct = 0;
            }

            previous_max = all_maxs[r];
            have_previous = true;
        }
    }
    CALI_MARK_END("correctness_check");

    // ============================================================
    // comm: Combine correctness results and element counts
    // ============================================================
    int global_correct = 0;
    int64_t global_count = 0;

    // CALI_MARK_BEGIN("comm");
    // CALI_MARK_BEGIN("comm_small");

    MPI_Allreduce(
        &local_correct,
        &global_correct,
        1,
        MPI_INT,
        MPI_LAND,
        MPI_COMM_WORLD
    );

    MPI_Allreduce(
        &local_count,
        &global_count,
        1,
        MPI_INT64_T,
        MPI_SUM,
        MPI_COMM_WORLD
    );

    // CALI_MARK_END("comm_small");
    // CALI_MARK_END("comm");

    if (rank == 0) {
        const bool correct =
            (global_correct != 0 && global_count == N);

        std::printf(
            "******************************************************\n"
        );
        std::printf("Array size: %lld\n", (long long)N);
        std::printf("Processors: %d\n", P);
        std::printf(
            "Elements after sorting: %lld\n",
            (long long)global_count
        );
        std::printf(
            "Correct: %s\n",
            correct ? "true" : "false"
        );
        std::printf(
            "******************************************************\n"
        );
    }

    CALI_MARK_END("main");

    // ----- Caliper / Adiak teardown -----
    mgr.stop();
    mgr.flush();
    adiak::fini();

    MPI_Finalize();
    return 0;
}
