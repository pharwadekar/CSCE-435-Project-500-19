#include "../shared_funcs.h"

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
    int32_t N = 0;
    std::string type;
    std::string scalability;

    if (!validate_input(argc, argv, P, rank, N, type, scalability)) {
        MPI_Finalize();
        return 1;
    }

    // Distribute N elements evenly
    const int32_t local_n = N / P;

    // ----- Caliper and Adiak setup -----
    cali::ConfigManager mgr;
    mgr.start();

    const char* algorithm = "sample_sort";
    const char* programming_model = "mpi";
    const char* data_type = "int";
    const char* implementation_source = "handwritten";

    const int32_t size_of_data_type = sizeof(int32_t);
    const int32_t input_size = N;
    const int32_t num_procs = P;
    const int32_t group_number = 19;  

    MPI_Comm communicator = MPI_COMM_WORLD;
    adiak::init(&communicator);
    adiak::launchdate();
    adiak::libraries();
    adiak::cmdline();
    adiak::clustername();

    adiak::value("algorithm", algorithm);
    adiak::value("programming_model", programming_model);
    adiak::value("data_type", data_type);
    adiak::value("size_of_data_type", size_of_data_type);
    adiak::value("input_size", input_size);
    adiak::value("input_type", type);
    adiak::value("num_procs", num_procs);
    adiak::value("scalability", scalability);
    adiak::value("group_num", group_number);
    adiak::value("implementation_source", implementation_source);

    CALI_MARK_BEGIN("main");

    // ============================================================
    // data_init_runtime
    // ============================================================
    CALI_MARK_BEGIN("data_init_runtime");

    std::vector<int32_t> local_data = initialize_data(local_n, N, rank, type);

    CALI_MARK_END("data_init_runtime");

    // ============================================================
    // sort: everything from the barrier to the final merge
    // ============================================================
    CALI_MARK_BEGIN("sort");

    CALI_MARK_BEGIN("comm");
    CALI_MARK_BEGIN("comm_small");
    MPI_Barrier(MPI_COMM_WORLD); // sync
    CALI_MARK_END("comm_small");
    CALI_MARK_END("comm");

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
    const int32_t samples_per_rank = P - 1;

    std::vector<int32_t> local_samples(static_cast<size_t>(samples_per_rank));

    CALI_MARK_BEGIN("comp");
    CALI_MARK_BEGIN("comp_small");
    {
        // Choose P-1 approximately evenly spaced samples.
        for (int32_t i = 0; i < samples_per_rank; ++i) {
            int32_t index = static_cast<int32_t>((static_cast<int32_t>(i + 1) * local_n) / P);

            if (index >= local_n) {
                index = local_n - 1;
            }

            local_samples[i] = local_data[index];
        }
    }
    CALI_MARK_END("comp_small");
    CALI_MARK_END("comp");

    // Gather samples on rank 0.
    std::vector<int32_t> all_samples;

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
        MPI_INT32_T,
        rank == 0 ? all_samples.data() : nullptr,
        samples_per_rank,
        MPI_INT32_T,
        0,
        MPI_COMM_WORLD
    );
    CALI_MARK_END("comm_small");
    CALI_MARK_END("comm");

    // Rank 0 sorts samples and selects splitters.
    std::vector<int32_t> pivots(
        static_cast<size_t>(samples_per_rank)
    );

    CALI_MARK_BEGIN("comp");
    CALI_MARK_BEGIN("comp_small");
    {
        if (rank == 0) {
            std::sort(all_samples.begin(), all_samples.end());

            for (int32_t i = 0; i < samples_per_rank; ++i) {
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
        MPI_INT32_T,
        0,
        MPI_COMM_WORLD
    );
    CALI_MARK_END("comm_small");
    CALI_MARK_END("comm");

    // ============================================================
    // comp: Find the bucket boundaries in the sorted local data
    // ============================================================
    std::vector<int> send_counts(static_cast<size_t>(P), 0);
    std::vector<int> send_displs(static_cast<size_t>(P), 0);

    CALI_MARK_BEGIN("comp");
    CALI_MARK_BEGIN("comp_large");
    {
        // lower_bound places values equal to a pivot in the
        // bucket immediately after that pivot.
        int32_t bucket_start = 0;

        for (int32_t i = 0; i < P; ++i) {
            int32_t bucket_end = local_n;

            if (i < P - 1) {
                bucket_end = static_cast<int32_t>(
                    std::lower_bound(
                        local_data.begin(), local_data.end(), pivots[i]
                    ) - local_data.begin()
                );
            }

            send_displs[i] = bucket_start;
            send_counts[i] = bucket_end - bucket_start;
            bucket_start = bucket_end;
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

    CALI_MARK_BEGIN("comp");
    CALI_MARK_BEGIN("comp_small");
    // Compute receive displacements and total receive size.
    int32_t recv_total = 0;

    for (int32_t i = 0; i < P; ++i) {
        recv_displs[i] = recv_total;
        recv_total += recv_counts[i];
    }

    std::vector<int32_t> received(
        static_cast<size_t>(recv_total)
    );
    CALI_MARK_END("comp_small");
    CALI_MARK_END("comp");

    // ============================================================
    // comm: Exchange bucket contents
    // ============================================================
    CALI_MARK_BEGIN("comm");
    CALI_MARK_BEGIN("comm_large");
    MPI_Alltoallv(
        local_data.data(),
        send_counts.data(),
        send_displs.data(),
        MPI_INT32_T,
        received.data(),
        recv_counts.data(),
        recv_displs.data(),
        MPI_INT32_T,
        MPI_COMM_WORLD
    );
    CALI_MARK_END("comm_large");
    CALI_MARK_END("comm");

    // ============================================================
    // comp: Merge the sorted runs received by this rank
    // ============================================================
    CALI_MARK_BEGIN("comp");
    CALI_MARK_BEGIN("comp_large");
    for (int32_t width = 1; width < P; width *= 2) {
        for (int32_t i = 0; i + width < P; i += 2 * width) {
            int32_t end = (i + 2 * width < P) ? recv_displs[i + 2 * width] : recv_total;
            std::inplace_merge(
                received.begin() + recv_displs[i],
                received.begin() + recv_displs[i + width],
                received.begin() + end
            );
        }
    }
    CALI_MARK_END("comp_large");
    CALI_MARK_END("comp");

    CALI_MARK_END("sort");

    // ============================================================
    // correctness_check: collect rank boundary information, then
    // check local order and global rank boundaries
    // ============================================================
    CALI_MARK_BEGIN("correctness_check");

    // ============================================================
    // Collect rank boundary information for correctness checking
    // ============================================================
    const int32_t local_min = received.empty()
        ? std::numeric_limits<int32_t>::max()
        : received.front();

    const int32_t local_max = received.empty()
        ? std::numeric_limits<int32_t>::min()
        : received.back();

    const int32_t local_count =
        static_cast<int32_t>(received.size());

    std::vector<int32_t> all_mins(static_cast<size_t>(P));
    std::vector<int32_t> all_maxs(static_cast<size_t>(P));
    std::vector<int32_t> all_counts(static_cast<size_t>(P));

    CALI_MARK_BEGIN("comm");
    CALI_MARK_BEGIN("comm_small");

    MPI_Allgather(
        &local_min, 1, MPI_INT32_T,
        all_mins.data(), 1, MPI_INT32_T,
        MPI_COMM_WORLD
    );

    MPI_Allgather(
        &local_max, 1, MPI_INT32_T,
        all_maxs.data(), 1, MPI_INT32_T,
        MPI_COMM_WORLD
    );

    MPI_Allgather(
        &local_count, 1, MPI_INT32_T,
        all_counts.data(), 1, MPI_INT32_T,
        MPI_COMM_WORLD
    );

    CALI_MARK_END("comm_small");
    CALI_MARK_END("comm");

    // ============================================================
    // correctness_check: Local order and global rank boundaries
    // ============================================================
    int32_t local_correct = 1;

    {
        // Check local sorted order.
        for (size_t i = 1; i < received.size(); ++i) {
            if (received[i - 1] > received[i]) {
                local_correct = 0;
                break;
            }
        }

        // Check ordering across all nonempty ranks.
        int32_t previous_max = 0;
        bool have_previous = false;

        for (int32_t r = 0; r < P; ++r) {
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

    // ============================================================
    // comm: Combine correctness results and element counts
    // ============================================================
    int32_t global_correct = 0;
    int32_t global_count = 0;

    CALI_MARK_BEGIN("comm");
    CALI_MARK_BEGIN("comm_small");

    MPI_Allreduce(
        &local_correct,
        &global_correct,
        1,
        MPI_INT32_T,
        MPI_LAND,
        MPI_COMM_WORLD
    );

    MPI_Allreduce(
        &local_count,
        &global_count,
        1,
        MPI_INT32_T,
        MPI_SUM,
        MPI_COMM_WORLD
    );

    CALI_MARK_END("comm_small");
    CALI_MARK_END("comm");

    CALI_MARK_END("correctness_check");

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
