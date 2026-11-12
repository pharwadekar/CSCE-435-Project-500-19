# CSCE 435 Group project

## 0. Group number:
Group 19, Section 500

## 1. Group members:

1. Brook Asnake
2. Pranav Harwadekar
3. Matthew Huang
4. Philipp Zhuravlev

## 2. Project topic (e.g., parallel sorting algorithms)

### Team Communication

We will use Slack as our communication channel for sharing the status of our work and coordination of our implementation. For our code development, analysis notebook files, and updating our Report.md file, we will use our project repository. Our group members will implement their respective algorithms and perform testing on them.

### Algorithm Assignments

| Member | Algorithm |
| --- | --- |
| Brook Asnake | Radix Sort |
| Pranav Harwadekar | Bitonic Sort |
| Matthew Huang | Sample Sort |
| Philipp Zhuravlev | Merge Sort |

### 2a. Brief project description (what algorithms will you be comparing and on what architectures)

- Bitonic Sort: Every rank sorts its own data and shares it with other ranks, taking the minimum or maximum data. This process continues until the entire data gets sorted among all ranks.
- Sample Sort: Each rank sorts its local data and selects P-1 evenly spaced samples. Rank 0 gathers and sorts the samples to choose P-1 splitters. The ranks exchange their buckets, then merge the sorted runs they receive. The final sorted data stays distributed across ranks.
- Merge Sort: Each rank sorts its own elements (size N/P), then ranks merge their sorted blocks in pairs. Each round halves the number of active ranks and doubles the block size, until rank 0 holds all N elements in sorted order.
- Radix Sort: For each digit, each rank creates a local frequency and share them globally to create the global prefix sum which are used as starting positions. Then we go through this prefix sum to find what position to place each element, which gives us a sorted list at the end.

### 2b. Pseudocode for each parallel algorithm

For all the implementations:
- N is the total number of elements.
- P is the number of MPI ranks.
- rank is the current process rank.
- Each rank initially holds N/P elements.
- All required input sizes are divisible by the required rank counts.

#### Common MPI Setup and Coordination
All four sorting algorithms will use MPI_Init to initialize MPI, MPI_Comm_rank to identify each process, and MPI_Comm_size to determine the total number of processes. Each process will generate its assigned portion of the input, and MPI_Barrier will synchronize processes before sorting. The presort barrier is included in the sorting and communication timings. During sorting, each implementation will use the communication calls described in its pseudocode, such as MPI_Sendrecv for bitonic sort, MPI_Alltoallv for sample and radix sort, and MPI_Send and MPI_Recv for merge sort. After sorting, MPI_Allgather will collect block boundaries to check global ordering, and MPI_Allreduce will combine correctness results across processes. Note that merge sort does not need MPI_Allgather and MPI_Allreduce, as rank 0 ends up holding the entire array and checks it directly. Finally, MPI_Finalize will end MPI execution.

#### Bitonic Sort — Pranav Harwadekar

```text
MPI_Init()
MPI_Comm_rank(MPI_COMM_WORLD, &rank)
MPI_Comm_size(MPI_COMM_WORLD, &P)

Read input size N and input type
local_size = N/P
Generate local_array with local_size elements
Allocate received_array with local_size elements

MPI_Barrier(MPI_COMM_WORLD)

Sort local_array in ascending order

for group_size = 2; group_size <= P; group_size *= 2:

    Divide ranks into consecutive groups of group_size
    Set alternating groups to ascending and descending order,
    starting with ascending

    for distance = group_size/2; distance >= 1; distance /= 2:

        Within each consecutive block of 2*distance ranks:
            Pair each rank in the first half with
            the rank distance positions above it

        partner = this rank's paired process

        MPI_Sendrecv(
            local_array, local_size, MPI_INT32_T, partner, 0,
            received_array, local_size, MPI_INT32_T, partner, 0,
            MPI_COMM_WORLD, MPI_STATUS_IGNORE
        )

        merged_array = merge both arrays in ascending order

        if the group's direction is ascending:
            if rank < partner:
                Keep the smaller half in local_array
            else:
                Keep the larger half in local_array
        else:
            if rank < partner:
                Keep the larger half in local_array
            else:
                Keep the smaller half in local_array

Check that local_array is sorted
MPI_Allgather() to collect each rank's first and last values
Check ordering between consecutive rank blocks
MPI_Allreduce() with MPI_LAND to combine correctness results

Save Caliper measurements and Adiak metadata
MPI_Finalize()
```

#### Sample Sort — Matthew Huang

```text
int N = size of array
int P = number of processors
int rank

MPI_Init()
MPI_Comm_rank(MPI_COMM_WORLD, &rank)
MPI_Comm_size(MPI_COMM_WORLD, &P)

# Generate local portion of input
local_data = generate N/P elements of the selected input type
MPI_Barrier(MPI_COMM_WORLD)
sort local_data in ascending order

# Select local samples
local_samples = select P-1 evenly spaced samples from local_data

# Collect samples on rank 0
MPI_Gather(local_samples, all_samples, ...)

if rank == 0:
    sort all_samples
    pivots = choose P-1 pivots

# Give every process the pivots
MPI_Bcast(pivots, ...)

# Divide local data into P buckets
for each element in local_data:
    determine bucket using pivots
    add element to bucket

# Determine how many elements are in each bucket
send_counts = sizes of buckets

# Exchange bucket sizes
MPI_Alltoall(send_counts, recv_counts, ...)

# Send each bucket to its corresponding rank
MPI_Alltoallv(
    buckets,
    send_counts,
    recv_counts,
    ...
)

# Merge the sorted runs received by this rank
merge received runs in pairs until one sorted local block remains

# Check global ordering
local_min = minimum(received_data), or INT32_MAX if empty
local_max = maximum(received_data), or INT32_MIN if empty
Gather local element counts to identify empty ranks

MPI_Allgather(local_min, all_mins, ...)
MPI_Allgather(local_max, all_maxs, ...)

local_correct = check local order and boundaries between nonempty rank blocks

# Combine correctness results
MPI_Allreduce(local_correct, global_correct, MPI_LAND)

MPI_Finalize()
```

#### Merge Sort — Philipp Zhuravlev

```text
MPI_Init()
MPI_Comm_rank(MPI_COMM_WORLD, &rank)
MPI_Comm_size(MPI_COMM_WORLD, &P)

local_size = N/P
local_data = generate local_size elements of the input type

MPI_Barrier(MPI_COMM_WORLD) // sync

sort local_data in ascending order
current_size = local_size // grows each merge

// merge sorted blocks in pairs
for step = 1; step < P; step *= 2:

    if rank % (2*step) == 0:
        // receiver: get partner's sorted block and merge
        partner = rank + step
        allocate received_data with current_size elements
        MPI_Recv(received_data, current_size, MPI_INT32_T,
                 partner, 0, MPI_COMM_WORLD, MPI_STATUS_IGNORE)
        local_data = merge local_data and received_data in ascending order
        current_size = current_size * 2

    else:
        // sender: send block to partner
        partner = rank - step
        MPI_Send(local_data, current_size, MPI_INT32_T,
                 partner, 0, MPI_COMM_WORLD)
        break

if rank == 0: // holds entire order
    check that local_data is sorted

save caliper measurements and adiak metadata
MPI_Finalize()
```

#### Radix Sort — Brook Asnake

```text
MPI_Init()
MPI_Comm_rank(MPI_COMM_WORLD, &rank)
MPI_Comm_size(MPI_COMM_WORLD, &P)

Read input size N and input type
local_size = N/P
local_array = generate local_size elements of the input type

MPI_Barrier(MPI_COMM_WORLD)

for each digit pass:

    local_counts = count frequency of each digit in local_array

    # Share freq across all ranks to global 
    MPI_Allgather(local_counts, all_counts, ...)

    start_positions = compute prefix sums over all_counts

    # Map each local element to its target global position and owning rank
    for each element in local_array:
        pos = get next global position for element's digit
        dest_rank = pos / local_size
        add (element, pos) to send bucket for dest_rank

    send_counts = sizes of each destination bucket

    # Send bucket sizes so each rank knows how many elements it will get
    MPI_Alltoall(send_counts, recv_counts, ...)

    # Send elements and their target positions to their ranks
    MPI_Alltoallv(send_elements, send_counts, recv_counts, ...)
    MPI_Alltoallv(send_positions, send_counts, recv_counts, ...)

    # Place each element  into its local position
    for each received (element, pos):
        local_array[pos - rank * local_size] = element

# Check that local_array is sorted
MPI_Allgather() to collect rank boundaries
Check ordering between consecutive rank blocks
MPI_Allreduce() with MPI_LAND to combine correctness results

Save Caliper measurements and Adiak metadata
MPI_Finalize()
```

### 2c. Evaluation plan - what and how will you measure and compare

The four sorting algorithms will be evaluated under identical input conditions and performance criteria.

#### Input Sizes and Types

- **Input sizes:** 2^18, 2^20, 2^22, 2^24, and 2^26 elements.
- **Input types:** Sorted, Random, ReverseSorted, and 1% perturbed.
- **MPI processes:** 2, 4, 8, 16, 32, 64, 128, 256, and 512.

Each implementation will use the same datasets, random seeds, and datatype.

#### Strong Scaling

The input sizes will remain constant while the number of MPI processes increases. The speed and relative speedups will be measured relative to the run on two processes. This will measure the ability of each algorithm to benefit from additional processes and where it is constrained by communications costs.

#### Weak Scaling

Input size and the number of MPI processes will both increase, but the number of elements per process will be kept constant. Each configuration provides 2^17 elements per process:

| MPI Processes | Total Input Size |
| --- | --- |
| 2 | 2^18 |
| 8 | 2^20 |
| 32 | 2^22 |
| 128 | 2^24 |
| 512 | 2^26 |

We will do this comparison of each of the algorithms and inputs based on the size of the problem and number of processes.

#### Measurements and Comparison

We measure computation (comp_large), communication (comm), and total sorting time. Maximum process time shows how long the slowest process takes; summed process time is reported separately and is not elapsed time. Each configuration is run three times. The team plots average the three per-run maximum times, while the individual merge plots use the fastest run. Bitonic also records minimum, mean, sum, and variance across processes using MPI_Wtime. The timing methods used for each analysis are described in Sections 4 and 6.


### 3a. Caliper instrumentation

All four algorithms use the required Caliper regions, as seen in the calltrees in 3c.

### 3b. Collect Metadata

All four programs record the required Adiak metadata.

### 3c. Calltrees

#### Merge Sort
Run on: N = 2^20, P = 4, Random, Avg time/rank (sec).
```
0.036 main
├─ 0.017 comm
│  ├─ 0.012 comm_large
│  │  ├─ 0.011 MPI_Recv
│  │  └─ 0.008 MPI_Send
│  └─ 0.006 comm_small
│     └─ 0.006 MPI_Barrier
├─ 0.018 comp
│  └─ 0.018 comp_large
├─ 0.000 correctness_check
└─ 0.001 data_init_runtime
0.010 MPI_Comm_dup
0.000 MPI_Finalize
0.000 MPI_Finalized
0.000 MPI_Initialized
```

#### Bitonic Sort

Implemented in `algos/bitonic_sort/main.cpp`, bitonic sort follows the lecture's stage-and-bit network: each rank sorts its local block, exchanges with its XOR partner using `MPI_Sendrecv`, and keeps the appropriate half in ascending order.
The code includes the required Caliper regions and Adiak metadata, with `MPI_Allgather` and `MPI_Allreduce` used to verify global ordering.
The calltree below was generated with Thicket from a successful run on Grace.

<!-- bitonic-calltree-start -->
Run on Grace: N = 2^20, P = 4, Random, Avg time/rank (sec).
Job 20156972 reported PASS. Generated using Thicket v2026.1.1 from
`bitonic_sort-1048576-4-Random-strong-20156972.cali`.

```text
0.073 MPI_Comm_dup
0.000 MPI_Finalize
0.000 MPI_Finalized
0.000 MPI_Initialized
0.030 main
├─ 0.003 comm
│  ├─ 0.001 comm_large
│  │  └─ 0.001 MPI_Sendrecv
│  └─ 0.001 comm_small
│     ├─ 0.000 MPI_Allgather
│     ├─ 0.000 MPI_Allreduce
│     └─ 0.001 MPI_Barrier
├─ 0.021 comp
│  ├─ 0.021 comp_large
│  └─ 0.000 comp_small
├─ 0.000 correctness_check
└─ 0.006 data_init_runtime
```

Times are rounded to three decimal places. The MPI entries outside `main` are separate profiling roots and are not included
in the annotated `main` time.
<!-- bitonic-calltree-end -->

#### Radix Sort

This implementation is a least-significant-digit radix sort on 32-bit integers using 8-bit digits.
In each pass, each rank calculates frequencies of each digit, shares them globally with `MPI_Allgather`, and finds global target offsets using local prefix sums.
Bucket sizes are exchanged with `MPI_Alltoall`, while local elements and their target positions are redistributed across ranks using `MPI_Alltoallv`.
Received elements are placed into their local spots to ensure it is a stable sort.

Run on Grace: N = 2^20, P = 4, Random, Avg time/rank (sec).
Job 20161498 reported PASS. Generated using Thicket v2026.1.1 from
`radix_sort-1048576-4-Random-strong-20161498.cali`.

```text
0.011 MPI_Comm_dup
0.000 MPI_Finalize
0.000 MPI_Finalized
0.000 MPI_Initialized
0.054 main
├─ 0.033 comm
│  ├─ 0.004 comm_large
│  │  └─ 0.003 MPI_Alltoallv
│  └─ 0.029 comm_small
│     ├─ 0.000 MPI_Allgather
│     ├─ 0.000 MPI_Allreduce
│     ├─ 0.000 MPI_Alltoall
│     └─ 0.028 MPI_Barrier
├─ 0.015 comp
│  ├─ 0.015 comp_large
│  └─ 0.000 comp_small
├─ 0.000 correctness_check
└─ 0.005 data_init_runtime
```

#### Sample Sort
Run on Grace: N = 2^20, P = 32, type = Random, Max time/rank (sec).

```text
0.033 main
├─ 0.000 data_init_runtime
├─ 0.032 sort
│  ├─ 0.030 comm
│  │  ├─ 0.029 comm_small
│  │  │  ├─ 0.023 MPI_Barrier
│  │  │  ├─ 0.000 MPI_Gather
│  │  │  ├─ 0.017 MPI_Bcast
│  │  │  └─ 0.000 MPI_Alltoall
│  │  └─ 0.001 comm_large
│  │     └─ 0.001 MPI_Alltoallv
│  └─ 0.003 comp
│     ├─ 0.003 comp_large
│     └─ 0.000 comp_small
└─ 0.001 correctness_check
   └─ 0.001 comm
      └─ 0.001 comm_small
         ├─ 0.000 MPI_Allgather
         └─ 0.001 MPI_Allreduce
0.000 MPI_Finalize
0.000 MPI_Initialized
0.000 MPI_Finalized
0.000 MPI_Comm_dup

```

## 4. Individual Performance Evaluation

### 4a. Test parameters

- Input sizes: 2^18, 2^20, 2^22, 2^24, and 2^26 elements.
- Input types: Sorted, Random, ReverseSorted, and 1% perturbed.
- MPI processes: 2, 4, 8, 16, 32, 64, 128, 256, and 512.

This gives 180 configurations per algorithm. With the three repeats specified
in Section 2c, a complete set contains 540 Caliper files per algorithm.

### 4b. Running the experiments

The programs take the input size, input type, and scaling mode as arguments.
Each algorithm has its own submit script in its folder (`algos/<algo>/submit_all.sh`),
which submits all test combinations and repeats.

### 4c. Timing measurements

The evaluation compares computation, communication, and total sorting time.
The individual sections describe which process statistics are available and
how repeated runs are combined. Direct sorting timers exclude input generation
and correctness checks. Where total time is calculated by subtracting separate
rank maxima, it is only an estimate of sorting time. Section 6 explains the
methods used for the team comparisons.

### 4d. Bitonic sort evaluation - Pranav Harwadekar

**Procedure.** Bitonic sort was tested on Grace using all the combinations in
Section 4a, with three runs per combination. The program was built in Release
mode. Runs with 2-32 processes used one node, while runs with 64 or more used
multiple nodes, with at most 32 processes per node.

Input generation uses the team's `algos/shared_funcs.cpp`, with SplitMix64 and
seed 49. A fixed input size gives the same data when the process count changes.
Here, 1% perturbed means replacing about 1% of the positions with values from
the full input range, rather than swapping pairs. The data uses int32_t and
MPI_INT32_T for exchanges.

**Measurements.** Computation (`comp_large`) includes local sorting, merging,
and copying. Communication (`comm`) includes the presort MPI_Barrier, annotated
under comm/comm_small, and the MPI_Sendrecv calls. Total time starts before the
barrier and ends when sorting finishes. It excludes input generation,
correctness checks, and file output. A process that finishes generation early
can still spend time waiting at the barrier.

Each graph point is the average of the maximum process time from three runs.
The graphs use MPI_Wtime measurements around the instrumented regions; Caliper
profiles are also saved for every run. Minimum, maximum, average, sum, and
population variance across processes are available for all three timing regions
in the [per-run statistics](algos/bitonic_sort/plots/per_run_statistics.csv).
The [summary](algos/bitonic_sort/plots/summary.csv) averages each statistic over
three runs. Total time is measured separately because the largest computation
and communication times may occur on different processes.

All 540 runs completed on October 22-23, 2026 and passed the local and
inter-process ordering checks. The data is saved in
[results_synced](algos/bitonic_sort/results_synced/). The older Section 3
calltree is not used for this evaluation.

**Total time for the largest input.** The below table contains the total time
for N=2^26. Best P is the number of processes with the lowest average time among
the tested counts. Speedup is calculated relative to the two-process time for
the same input type.

| Input type | T(2), seconds | Best P | Best time, seconds | Best speedup | T(512), seconds |
| --- | ---: | ---: | ---: | ---: | ---: |
| Sorted | 0.541140 | 256 | 0.177273 | 3.05 | 0.185629 |
| Random | 2.951667 | 512 | 0.173068 | 17.05 | 0.173068 |
| ReverseSorted | 0.410377 | 256 | 0.155150 | 2.65 | 0.193365 |
| 1% perturbed | 2.145699 | 256 | 0.171355 | 12.52 | 0.176509 |

The below table shows total sorting time across processes for N=2^26 with 512 processes. Each
column is averaged over three runs. The sum adds the times of all processes,
so it is measured in processor-seconds and is not the time taken by the whole
run. Variance shows how much the process timings differ within a run.

| Input type | Min, s | Max, s | Mean, s | Sum, processor-s | Rank variance, s^2 |
| --- | ---: | ---: | ---: | ---: | ---: |
| Sorted | 0.113662 | 0.185629 | 0.173190 | 88.673271 | 0.000366 |
| Random | 0.125574 | 0.173068 | 0.161654 | 82.766855 | 0.000073 |
| ReverseSorted | 0.137982 | 0.193365 | 0.182485 | 93.432531 | 0.000210 |
| 1% perturbed | 0.114196 | 0.176509 | 0.164144 | 84.041525 | 0.000299 |

### 4e. Radix sort evaluation - Brook Asnake

**Procedure.** Radix sort was tested on Grace with 3 runs per combination (540 Caliper files total). We implemented a 32-bit integer LSD radix sort using 4 passes of 8-bit digits (radix = 256). Runs with 2–32 processes ran on a single node (up to 48 cores), while 64–512 processes ran across multiple nodes. Data generation uses `algos/shared_funcs.cpp` with SplitMix64 and seed 49 so inputs stay consistent across process counts.

**Measurements.**
- `comp_large`: Local histogram counting, scattering elements into send buffers, and placing received elements into local arrays.
- `comp_small`: Local prefix sums to calculate global bucket offsets.
- `comm_small`: Presort barrier, exchanging digit counts with `MPI_Allgather`, and exchanging bucket sizes with `MPI_Alltoall`.
- `comm_large`: Redistributing elements and target positions across ranks with `MPI_Alltoallv`.
- `total_time`: Total sorting time (`main` minus `data_init_runtime` and `correctness_check`). All measurements use maximum rank time (`Max time/rank`).

**Total time for the largest input.** The table below shows the total runtime for N = $2^{26}$. Best P is the process count with the lowest runtime, and speedup is relative to $T(2)$.

| Input type | T(2), seconds | Best P | Best time, seconds | Best speedup | T(512), seconds |
| --- | ---: | ---: | ---: | ---: | ---: |
| Sorted | 3.492131 | 128 | 0.267106 | 13.07 | 0.371998 |
| Random | 2.813701 | 128 | 0.219092 | 12.84 | 0.345435 |
| ReverseSorted | 3.483228 | 128 | 0.263987 | 13.19 | 0.387584 |
| 1% perturbed | 2.820741 | 128 | 0.227243 | 12.41 | 0.416106 |

### 4f. Sample sort evaluation

**Procedure.**
Sample sort was tested on Grace with inputs described in 4b. The program was built in Release mode, and runs with 64 or more processes used multiple nodes, with at most 32 processes per node. 

Input generation uses the team's `algos/shared_funcs.cpp`, the same as the other algorithms.

**Measurements.**
The `comp` region measures the computation performed by the algorithm, with `comp_large` capturing the main operations such as local sorting, partitioning elements into buckets, and sorting received elements. The `comm` region measures the total time spent on MPI communication, including both smaller collective operations (`comm_small`, such as `MPI_Bcast` and `MPI_Alltoall`) and large-scale data redistribution (`comm_large`, primarily `MPI_Alltoallv`). We report `comp_large` and `comm` to compare computation and communication costs, along with `total_time`, calculated by excluding data initialization and correctness checking from the overall runtime.

**Total time for the largest input.**

The table below shows the total time for \(N = 2^{26}\). Best P is the process count with the lowest runtime, and speedup is relative to the two-process time \(T(2)\).

| Input type | T(2), seconds | Best P | Best time, seconds | Best speedup | T(512), seconds |
|---|---:|---:|---:|---:|---:|
| Sorted | 0.563 | 32 | 0.044 | 12.93 | 0.314 |
| Random | 2.866 | 256 | 0.145 | 19.78 | 0.238 |
| ReverseSorted | 0.476 | 32 | 0.043 | 11.03 | 0.372 |
| 1% perturbed | 2.165 | 64 | 0.095 | 22.82 | 0.191 |

The optimal processor count was P = 32 for Sorted and ReverseSorted inputs, P = 64 for Perturbed, and P = 256 for Random. Random and Perturbed inputs benefited from more processors because their higher computational costs allowed additional parallelism to outweigh communication overhead. The best speedups ranged from 11.03 for ReverseSorted to 22.82 for Perturbed. At P = 512, runtime increased for all input types, suggesting that communication overhead outweighed further computational savings.

The table below shows the per-rank computation time (`comp_large`) for \(N = 2^{26}\) and \(P = 512\).

| Input type | Min time/rank (s) | Max time/rank (s) | Avg time/rank (s) | Total time (s) | Variance time/rank |
|---|---:|---:|---:|---:|---:|
| Sorted | 0.001051 | 0.001304 | 0.001122 | 0.574558 | 1.981810e-09 |
| Random | 0.011885 | 0.013968 | 0.012529 | 6.414830 | 9.463070e-08 |
| ReverseSorted | 0.000852 | 0.001081 | 0.000958 | 0.490682 | 1.633710e-09 |
| 1% perturbed | 0.004537 | 0.009271 | 0.006047 | 3.096100 | 5.257850e-07 |

The second table shows per-rank `comp_large` timings at N = 2^26 and P = 512. Random input had the highest computation time, followed by Perturbed, Sorted, and ReverseSorted. For Random input, the maximum computation time was only 1.11 times the average, while Perturbed showed somewhat greater imbalance at 1.53 times the average. Overall, sample sort distributed computational work effectively across ranks, even at P = 512.

### 4g. Merge sort evaluation - Philipp Zhuravlev

**Procedure.** For merge_sort, I ran each combination of section 4a, with 540 runs in total: for each N (2^18, 2^20, 2^22, 2^24 and 2^26), P (2, 4, 8, 16, 32, 64, 128, 256 and 512) and the four input types (Sorted, ReverseSorted, Random and 1% perturbed), three times each to smooth out errors and residuals. All runs passed the correctness check. For better performance, the program was run in Release mode; runs with 2-32 processes were staged on a single node, while 64-512 were on 32 processes per node. As with the other programs, input was generated using the shared initialize_data methods to ensure the same initial condition as the other algorithms. Several data generation methods were tested, including srand() and rand(); mt19937; and finally, SplitMix64, the pseudo-RNG used in Java 8's SplittableRandom. The latter led to the best results, as it computes each element directly from its index, so every rank does the same amount of work. Compare that to rand(), whose randomized data changes depending on P size, which makes comparison between P sizes harder. After data generation and before sorting, MPI_Barrier synchronizes the processes.

For sorting, each rank first sorts its elements (an amount equal to N/P) locally with C++ standard library std::sort. Then, for each round, half the remaining ranks MPI_Send their sorted blocks to a partner, which MPI_Recvs them, and drop out. The receiving partner then merges the two blocks. In the end, rank 0 holds all N elements.

**Measurements.** Caliper measurements are divided into comp and comm. comp_large covers the local std::sort and all block merges, including the allocation of merge buffers. Note that merge sort has no need for comp_small measurements, as merge sort has no pivots or splitters to sort. comm_small measures the MPI_Barrier synchronization, while comm_large contains the MPI_Send and MPI_Recv calls between block partners. comm measures both. Total time is main minus data_init_runtime and correctness_check. All plotted times are the maximum time per rank, as the sort is only done once the slowest rank is, using the fastest of the three runs.

The table below shows total time for N = 2^26, showing Best P for the most effective process count (essentially the lowest time), as well as speedup relative to the time at P = 2, also for N = 2^26.

| Input type | T(2), seconds | Best P | Best time, seconds | Best speedup | T(512), seconds |
| --- | ---: | ---: | ---: | ---: | ---: |
| Sorted | 0.595 | 256 | 0.331 | 1.80 | 0.362 |
| Random | 2.951 | 256 | 0.728 | 4.06 | 0.776 |
| ReverseSorted | 0.471 | 128 | 0.311 | 1.52 | 0.340 |
| 1% perturbed | 2.264 | 256 | 0.349 | 6.49 | 0.369 |

One expects a best P somewhere between P = 2 and P = 512, i.e. one that keeps MPI communication low, but still splits up the computation. Indeed, that P is 256 for all input types sans ReverseSorted, which is fastest at P = 128.

The second table below shows per-rank comp_large timings, where the largest values, N = 2^26 and P = 512, have been chosen as they show the differences between ranks most clearly. Each column is taken from the fastest of the three runs.

| Input type | Min, s | Max, s | Mean, s | Sum, processor-s | Rank variance, s^2 |
| --- | ---: | ---: | ---: | ---: | ---: |
| Sorted | 0.000990 | 0.287178 | 0.003921 | 2.007630 | 0.000232 |
| Random | 0.006812 | 0.698468 | 0.013660 | 6.994070 | 0.001364 |
| ReverseSorted | 0.000715 | 0.272334 | 0.003475 | 1.779190 | 0.000212 |
| 1% perturbed | 0.003772 | 0.296496 | 0.008014 | 4.103080 | 0.000233 |

Here, it is immediately apparent that Random is the slowest of the four input types, while 1% perturbed is second slowest, at less than half of Random's time. This is also to be expected, as at P = 512 the slowest rank is rank 0, which mostly merges, and merging Random blocks is much slower than merging the already ordered Sorted and ReverseSorted blocks.

Notably, at P = 512, the slowest rank spends 0.698 s computing on Random input, while the average rank spends 0.014 s, about 51 times less. This is because rank 0 does every final merge by itself, while most other ranks send their block early on and then wait.

## 5. Individual Plots

For each algorithm, the required figures cover comp_large, comm, and total time.
Each timing region has five strong-scaling time plots, one speedup plot at
N=2^26, and one weak-scaling plot. This gives 21 plots per algorithm, with
four input-type curves in each plot.

The sample and radix individual results below differ from the updated team
results in Section 6. Their saved individual analyses use different timing
methods and earlier results, so use Section 6 for comparisons across algorithms.

### Bitonic sort figures and analysis

The below graphs show computation, communication, and total time for bitonic
sort. They were generated using the [analysis notebook](algos/bitonic_sort/analysis.ipynb)
and [plotting script](algos/bitonic_sort/plot_results.py), using the averaging
method in Section 4d. The time graphs use logarithmic vertical scales.

For strong scaling, the input size stays the same while the process count
increases. Speedup is calculated as T(2)/T(P), where T(2) is the two-process
time for the same input and timing region. The dashed P/2 line shows ideal
speedup for comparison. Communication time by itself is not expected to follow
this ideal line. For weak scaling, each process keeps 2^17 elements. The
process counts are 2, 8, 32, 128, and 512, with the total input increasing from
2^18 to 2^26. These five points reuse the matching strong-scaling runs.

**Computation.** For Random input with N=2^26, computation time goes down from
2.924525 seconds with two processes to 0.030621 seconds with 512 processes.
This is about 95.51 times faster. As the number of processes increases, each
process has fewer elements to sort and merge.

Sorted and ReverseSorted inputs take less computation time at two processes,
with 0.516338 and 0.386007 seconds respectively. Their computation time also
decreases with more processes, but they have less calculation time to save.
The 1% perturbed input takes 2.119127 seconds at two processes, which is much
closer to Random than Sorted. This shows that changing only a small part of
the sorted input can still have a large effect on the computation time. These
timings include local sorting, merging, and copying, so they do not show how
much time each of those operations takes separately.

**Communication.** Each process exchanges its block with another process and
keeps the required half after merging. With two processes, there is one round
of exchanges. With 512 processes, there are 45 rounds. The number of rounds is
L(L+1)/2, where L=log2(P). Although each block becomes smaller in strong
scaling, there are more rounds of communication and waiting. Local sorting
has a cost of O((N/P) log(N/P)), while merging across the rounds adds
O((N/P) log^2(P)) work.

For Random input with N=2^26, communication time rises from 0.063805 seconds
with two processes to 0.148102 seconds with 512 processes. Computation becomes
faster, but the extra communication limits the total speedup to 17.05, compared
with the ideal value of 256.

To compare the communication share, the communication times of all processes
were added and divided by the sum of their total times. These percentages were
then averaged over the three runs. For Random input, communication increases
from 1.53% of the summed process time at two processes to 83.48% at 512.
At 512 processes, it accounts for 92.74% for Sorted, 93.40% for ReverseSorted,
and 89.49% for 1% perturbed. Communication and waiting therefore account for
most of the process time at this count.

All input types use the same number of exchanges, but communication time also
includes waiting inside MPI calls. These measurements do not separate waiting
from data transfer.

**Total time and input size.** For Random input, the lowest total time occurs
at 2, 4, 32, 128, and 512 processes as the input size increases from 2^18 to
2^26. The smaller inputs have less sorting work per process, so using more
processes does not always improve their run time.

For N=2^18, Random total time rises from 0.008758 seconds with two processes
to 0.130766 seconds with 512 processes, about 14.93 times slower. At this size,
the extra communication and waiting become larger than the computation savings.
For N=2^26, Random total time is 0.173767 seconds with 256 processes and
0.173068 seconds with 512 processes. This is only a 0.4% improvement when the
number of processes doubles. The other three input types have their lowest
average time at 256 processes and then become slower at 512. For the largest
input, the benefit of adding processes is therefore small by 256-512 processes.

**Weak scaling.** Each process keeps the same number of elements, but it still
has more exchanges and merges to perform as the process count increases.
There are 1, 6, 15, 28, and 45 rounds at the five tested process counts.
For Random input, computation time rises from 0.008202 to 0.030621 seconds,
while communication time rises from 0.000609 to 0.148102 seconds.
The below table shows the increase in total time for each input type.

| Input type | Total at P=2, N=2^18 (s) | Total at P=512, N=2^26 (s) | Runtime growth |
| --- | ---: | ---: | ---: |
| Sorted | 0.002165 | 0.185629 | 85.76x |
| Random | 0.008758 | 0.173068 | 19.76x |
| ReverseSorted | 0.006765 | 0.193365 | 28.58x |
| 1% perturbed | 0.007104 | 0.176509 | 24.85x |

Total time increases for all four input types instead of staying constant.
The extra rounds add work even though the local input size stays the same.
The four input types have closer total times at 512 processes, where
communication and waiting take most of the time.

**Differences between runs.** Each point is based on three runs, and the graphs
do not include error bars. For Random input with N=2^26, the individual total
times range from 0.151766 to 0.205265 seconds at 256 processes and from 0.151914
to 0.194614 seconds at 512 processes. These ranges overlap, so the small
average improvement does not show that 512 processes will always be faster.

Some timings rise and fall, such as ReverseSorted at eight processes.
Waiting, node placement, and differences between runs may affect these results,
but the measurements do not show the exact cause of each increase.

**Computation (comp_large): strong scaling times**

![Bitonic comp_large, strong scaling at N=2^18](algos/bitonic_sort/plots/comp_large_strong_262144.png)

![Bitonic comp_large, strong scaling at N=2^20](algos/bitonic_sort/plots/comp_large_strong_1048576.png)

![Bitonic comp_large, strong scaling at N=2^22](algos/bitonic_sort/plots/comp_large_strong_4194304.png)

![Bitonic comp_large, strong scaling at N=2^24](algos/bitonic_sort/plots/comp_large_strong_16777216.png)

![Bitonic comp_large, strong scaling at N=2^26](algos/bitonic_sort/plots/comp_large_strong_67108864.png)

**Computation (comp_large): speedup at N=2^26 and weak scaling**

![Bitonic comp_large, strong scaling speedup](algos/bitonic_sort/plots/comp_large_speedup.png)

![Bitonic comp_large, weak scaling with N/P=2^17](algos/bitonic_sort/plots/comp_large_weak.png)

**Communication (comm): strong scaling times**

![Bitonic comm, strong scaling at N=2^18](algos/bitonic_sort/plots/comm_strong_262144.png)

![Bitonic comm, strong scaling at N=2^20](algos/bitonic_sort/plots/comm_strong_1048576.png)

![Bitonic comm, strong scaling at N=2^22](algos/bitonic_sort/plots/comm_strong_4194304.png)

![Bitonic comm, strong scaling at N=2^24](algos/bitonic_sort/plots/comm_strong_16777216.png)

![Bitonic comm, strong scaling at N=2^26](algos/bitonic_sort/plots/comm_strong_67108864.png)

**Communication (comm): speedup at N=2^26 and weak scaling**

![Bitonic comm, strong scaling speedup](algos/bitonic_sort/plots/comm_speedup.png)

![Bitonic comm, weak scaling with N/P=2^17](algos/bitonic_sort/plots/comm_weak.png)

**Total algorithm time: strong scaling times**

![Bitonic total, strong scaling at N=2^18](algos/bitonic_sort/plots/total_strong_262144.png)

![Bitonic total, strong scaling at N=2^20](algos/bitonic_sort/plots/total_strong_1048576.png)

![Bitonic total, strong scaling at N=2^22](algos/bitonic_sort/plots/total_strong_4194304.png)

![Bitonic total, strong scaling at N=2^24](algos/bitonic_sort/plots/total_strong_16777216.png)

![Bitonic total, strong scaling at N=2^26](algos/bitonic_sort/plots/total_strong_67108864.png)

**Total algorithm time: speedup at N=2^26 and weak scaling**

![Bitonic total, strong scaling speedup](algos/bitonic_sort/plots/total_speedup.png)

![Bitonic total, weak scaling with N/P=2^17](algos/bitonic_sort/plots/total_weak.png)

### Radix sort figures and analysis

The plots below show computation time (`comp_large`), communication time (`comm`), and total time for radix sort using maximum time across ranks.

**Computation.** For $N = 2^{26}$ with Random input, computation time drops from 2.3602s at 2 processes to 0.0136s at 512 processes. This scales almost linearly because each rank only processes $N/P$ elements per pass. Unlike comparison sorts, radix sort does the same bitwise shifts and counting regardless of input order. All four input types scale similarly, though Sorted and ReverseSorted take slightly longer at low process counts because their numbers share upper-byte values, concentrating data into fewer buckets during the local scatter step.

**Communication.** Communication shows two clear trends based on node boundaries:
- On a single node ($2 < P < 32$), ranks communicate through fast shared memory. As process count increases, each rank sends smaller messages, so communication drops from 0.4491s at $P = 2$ down to 0.1198s at $P = 32$.
- Across multiple nodes ($64 < P < 512$), messages travel across the network using InfiniBand. Network latency and synchronization in `MPI_Alltoallv` cause communication time to rise back up to 0.3359s at 512 processes.

**Total time and speedup.** For $N = 2^{26}$ with Random input, total time is lowest at 128 processes (0.2191s, a 12.84x speedup over $P = 2$). Beyond 128 processes, adding more ranks hurts performance because communication overhead outgrows the computation savings. At 512 processes, computation takes only 13.6 ms, while communication takes 335.9 ms (about 97% of total runtime), dropping speedup to 8.15x.

**Weak scaling.** For weak scaling ($N/P = 2^{17} = 131,072$ elements per process), local computation stays nearly flat between 7–14 ms across all process counts since work per rank is constant. However, total time grows from 0.0098s at $P = 2$ to 0.3454s at $P = 512$ (for Random input) because the collective all-to-all communication costs grow with process count.

**Computation (comp_large): strong scaling across problem sizes**

![Radix comp_large, strong scaling](algos/radix_sort/analysis/plots/combined_strong_scaling_comp_large.png)

**Communication (comm): strong scaling across problem sizes**

![Radix comm, strong scaling](algos/radix_sort/analysis/plots/combined_strong_scaling_comm.png)

**Total algorithm time: strong scaling across problem sizes**

![Radix total time, strong scaling](algos/radix_sort/analysis/plots/combined_strong_scaling_total_time.png)

**Strong scaling speedup at $N = 2^{26}$**

![Radix strong scaling speedup](algos/radix_sort/analysis/plots/combined_speedup.png)

**Weak scaling with $N/P = 2^{17}$**

![Radix weak scaling](algos/radix_sort/analysis/plots/combined_weak_scaling.png)

### Sample sort figures and analysis

The graphs below show computation time (`comp_large`), communication time (`comm`), and total time for sample sort. Strong scaling results will be discussed, followed by speedup and weak scaling results.

**Computation** 

![Sample comp_large, strong scaling](algos/sample_sort/analysis/plots/comp_large_strong.png)

Computation showed a clear downwards trend as the number of processors increased, with little difference in the quality of the trend between different input types. 
Also, the Perturbed and Randomly generated inputs are noticeably slower than the Sorted and Reverse Sorted inputs. The initial local sort uses `std::sort`, a quicksort implementation, which can handle ordered data efficiently, while random and perturbed data may require more element rearrangements. The input distribution also affects sample selection, pivot quality, and how evenly elements are distributed among buckets. These factors influence both the amount of sorting required after `MPI_Alltoallv` and the resulting computation time.
Overall, the algorithm had the best computation time on reverse-sorted data, followed by sorted and perturbed data, while random data resulted in the slowest computation.



**Communication** 

![Sample comm, strong scaling](algos/sample_sort/analysis/plots/comm_strong.png)

Communication for random, sorted, and reverse sorted data followed a similar trend. The times was low for $P <= 32$, and seemed to decrease as P increased to 32. This is because the increased number of processes mean that the size of the data that must be sent by each rank is smaller. 
However, there is a large jump in communication times at $P = 64$ since two nodes are required instead of just one, adding network communication time to messages between the nodes. As a result, as we further increase the number of processes, the communication time continues to rise. 

On the other hand, the communication time for sorting the perturbed data diverged from the other input types as we increaased the input size. The time for small P was high, nearly reaching 0.9s for $N = 2^{26}$ and $P = 2$, and decreased as P increased to 32. 
Further investigation showed that this was primarily due to increased time spent in `MPI_Bcast`, likely caused by computational load imbalance between ranks. Since perturbed data contains randomly displaced elements, some ranks may receive more disordered portions of the input than others, resulting in differences in local sorting time. Ranks that finish sorting earlier may then spend more time waiting during collective communication. As the number of processors increases, each rank handles fewer elements, potentially reducing these synchronization delays and the resulting communication time.


**Total time** 

![Sample total time, strong scaling](algos/sample_sort/analysis/plots/total_strong.png)

For total sorting time, we can observe an interesting change in the type of trend as we increase the input size. 
For $N=2^{18}$, the time starts low for small P, and sharply increases once multiple nodes start to be used at $P = 64$. This follows the trend for the communication time.  
However, for $N=2^{22}$, we can see a U-shaped pattern for random and perturbed data where the total time is high for small and large P. 
At $N=2^{26}$, the trends for all input sizes closely follow the plot for computation, with a smaller but significant increase at higher P due to communication costs. 
Therefore, we can see that computation generally dominates as the input size increases, while communication dominates for small input size. 
We also can see that random and perturbed data perform worse than sorted and reverse sorted data at smaller N and P. However, at $N=2^{26}$ and $P=512$, we see that perturbed data performs the best, followed by random, sorted, and reverse sorted data, which performed the worst. 

**Speedup**

![Sample strong scaling speedup](algos/sample_sort/analysis/plots/speedup.png)

At $N=2^{26}$, computation speedup for reverse sorted and sorted data actually surpasses the ideal line, while perturbed and random data are slightly below it. This could be due to an overperformance at $P=2$ inflating the speedup for the other measurements. 

For communication, the speedup for perturbed data is much higher than the rest, and peaks at roughly 15x speedup at $P=32$ before falling off after multiple nodes are needed. Again, the added network communication time for multiple nodes significantly decreases the ability for further speedup. For all input types besides perturbed, communication speedup crashes down to less than 1x as we increase P to 512.

We can see that the total speedup follows a similar pattern to the communication speedup, but with random and perturbed input peaking at around 20x speedup at $P=64$, and decreasing to roughly 12x speedup at $P=512$. Sorted and reverse sorted data peak at a speedup of roughly 12x at $P=32$ and decrease to roughly 2x speedup at $P=512$.

**Weak scaling** 

![Sample weak scaling](algos/sample_sort/analysis/plots/weak.png)

In weak scaling ($N/P = 2^{17} = 131,072$ elements per process), computation stays relatively constant as the number of processes increased, except for random input, which instead increased steadily as P increased, and perturbed input, which jumped at the boundary from one node to multiple. This increase may reflect additional overhead from coordinating work across more processes and nodes. 
However, the trend for communication was much more clear. Communication times increased significantly as we increased N and P for number of processors greater than 32 due to the communication costs across nodes, as well as the increased size of messages. Communication clearly dominates the total runtime for runs with more than 32 processes, as the total weak scaling plot is very similar to the communication weak scaling plot.

### Merge sort figures and analysis

The graphs below show comp_large, comm and total time for merge sort, generated by the [analysis notebook](algos/merge_sort/analysis.ipynb). Speedup is calculated with T(2)/T(P), with the dashed line showing the ideal speedup of P/2. For weak scaling, no extra runs were needed: from the existing runs, I picked the five combinations where every process gets the same 2^17 elements, i.e. N = 2^18 at P = 2, 2^20 at P = 8, 2^22 at P = 32, 2^24 at P = 128 and 2^26 at P = 512.

**Computation**

![Merge comp_large, strong scaling](algos/merge_sort/plots/comp_large_strong.png)

In general, computation stops getting faster. Random at N = 2^26 is the clearest example; it drops significantly from 2.93 s at P = 2 to 1.17 s at P = 8, but then flattens out, staying at around 0.7-0.8 s from P = 32 onwards. This is because while the local std::sort shrinks with each P (that is, N/P), rank 0 still has to merge all N elements in the last round, no matter the amount of ranks, meaning computation hits a floor, as in Amdahl's law. 2^26 is however the most visible decrease and flattening, as 1% perturbed takes longer to flatten to the level of Sorted and ReverseSorted (at around P = 256 or P = 512), all the while Sorted and ReverseSorted remain relatively flat from about P = 16 at all sizes. This makes sense, as Sorted and ReverseSorted take little time to sort locally, unlike Random and 1% perturbed.

**Communication**

![Merge comm, strong scaling](algos/merge_sort/plots/comm_strong.png)

Unlike computation, comm behaves differently depending on N. With larger Ns, comm stays flat between Ps, that is about 0.1-0.15 s at 2^26. This is because all elements have to reach rank 0, which ends up receiving about N elements in total, no matter the P. For smaller Ns, comm time grows significantly with larger Ps, e.g. for N = 2^18, an increase from 0.9 ms to 76 ms. This is due to the increase in rounds (log2(P)) for each increase in P, each adding some overhead; at 2^18, communication takes longer than computation from about P = 32 onwards. Note also the significant jump for lower Ns from P = 32 to 64. This is because the processes are now split between two nodes rather than one, as some messages now have to go over the network, which is slower. At larger Ns, this matters little however, as large data transfers overshadow network latency. Lastly, 1% perturbed is an outlier at P = 2 (0.99 s vs 0.14 s for Random), as one rank finishes its local std::sort earlier and waits for its partner, which is essentially load imbalance. This is likely because std::sort handles outliers larger than all other values less efficiently, which only rank 0's half has.

**Total time**

![Merge total, strong scaling](algos/merge_sort/plots/total_strong.png)

Comparing the total graphs to comp and comm shows which of the two dominates. For smaller Ns, comm dominates at larger Ps, and at larger Ns, comp dominates. Furthermore, comm "overtakes" comp at varying Ps, which move with N and depend on the input type: for example, for Random, this happens at P = 32 for N = 2^18 and P = 128 for 2^22, while for Sorted and ReverseSorted it happens as early as P = 8 at 2^18, as their computation time is small to begin with. At 2^26, comp dominates for all input types, and at 2^24 for all but Sorted, ReverseSorted and 1% perturbed at P = 512.

**Speedup**

![Merge speedup at N=2^26](algos/merge_sort/plots/speedup.png)

Once again I use N = 2^26 as my baseline, as the largest N has the least noise. Here, only comp speedup comes close to the ideal P/2, and only up until about P = 8, after which it flattens out at between 1.7 (ReverseSorted) and 7.5 (1% perturbed). comm barely speeds up at all, staying around 1 for Random, Sorted and ReverseSorted, as rank 0 receives about N elements no matter the P. Curiously, 1% perturbed seemingly matches the ideal P/2 for comm, and even goes slightly above it at P = 4 and 8, but only because its comm at P = 2 is inflated by the aforementioned load imbalance.

**Weak scaling**

![Merge weak scaling](algos/merge_sort/plots/weak.png)

For weak scaling, we zoom into the aforementioned constant 2^17 elements per process, where in theory the time should stay the same. However, Random's total time increases from 8.9 ms at P = 2 to 776 ms at P = 512. Notably, the increase is driven mostly by computation, which makes up 8.5 of 8.9 ms at P = 2 and 698 of 776 ms at P = 512. This makes sense, as every rank's local sort stays at 2^17 elements, but rank 0 still has to merge all N elements, and N grows along with the amount of processes.

**Differences between runs**

The three runs differ significantly for lower Ns, namely N = 2^18 and 2^20, where the slowest run takes about 50-60% longer than the fastest. These are short runs, only a few milliseconds, and are thus highly sensitive to noise from other jobs and the network writ large. However, at N = 2^26, the slowest run takes only about 7% longer, since these runs take up to a few seconds. This also explains why the curves for lower Ns are more erratic, while those for larger Ns are smoother.

## 6. Team Plots 

The 18 required team plots are grouped into five figures below: three strong-scaling time plots, three speedup plots, and twelve weak-scaling plots. Each required plot compares all four algorithms. Weak scaling covers all four input types and all five input sizes, with one plot of four algorithm lines for each input type and timing region. Note that the strong-scaling figure and the comp_large and total weak-scaling figures have a second row, zoomed into P = 32 to P = 512 or without merge, to make the graphs more readable, as lines would otherwise be squashed together.

All the graphs below were generated using the [team analysis notebook](algos/team_analysis.ipynb). Computation and communication times are the maximum time per rank, averaged over three runs. Total time comes from the sorting region for radix and sample. For the saved bitonic and merge profiles, the team notebook estimates it as main minus data_init_runtime and correctness_check, each taken as the maximum over all ranks. These maxima can come from different ranks, so bitonic and merge total times and their total speedups are estimates, even though the plot axes say maximum time per rank. The notebook excludes communication inside correctness_check. Bitonic Sections 4-5 instead use directly measured MPI_Wtime values. The individual merge plots use the fastest repeat, while the team plots average all three. Strong scaling uses Random input at N = 2^26, while weak scaling uses the five combinations where N/P = 2^17, i.e. N = 2^18 at P = 2, 2^20 at P = 8, 2^22 at P = 32, 2^24 at P = 128 and 2^26 at P = 512.

**Strong scaling**

![Team strong scaling](algos/plots/team_strong.png)

For Random input with N = 2^26, computation time decreases as more processes
are used because each process has fewer elements to sort. Radix and sample
have lower computation times at high process counts, while merge levels off
because rank 0 still performs the final merge. Bitonic continues to improve,
but the number of exchange-and-merge rounds increases from 1 at two processes
to 45 at 512 processes. This adds communication and limits the improvement.
At 512 processes, bitonic has lower measured communication time than radix
and sample. The estimated total-time graph places bitonic lowest at
256 and 512 processes. In the direct bitonic measurements from Section 4,
total time decreases from 2.951667 seconds at two processes to 0.173767 seconds
at 256 and 0.173068 seconds at 512. The last step improves by only about 0.4%,
and the ranges of the three runs overlap. For this input, increasing the
process count beyond 256 gives very little additional improvement.

**Speedup**

![Team speedup](algos/plots/team_speedup.png)

Speedup is $T(2)/T(P)$, using Random input with $N = 2^{26}$.
Each algorithm is compared with its own two-process time, so its speedup
at $P = 2$ is 1. The dashed line shows ideal speedup of $P/2$ for computation and total time.
For communication, it marks 1x, meaning no change from the two-process time.

**Computation speedup**

Radix and sample scale best, reaching 165.12x and 197.69x at 512 processes. Radix handles fewer elements per process in each digit pass. Sample sorts its local input and then merges the sorted runs it receives. Bitonic reaches 96.91x in the Caliper-based team plot, compared with 95.51x from MPI_Wtime in Section 5. These timers cover slightly different boundaries around the same work. Bitonic needs more exchange and merge rounds as processes increase. Merge levels off near 4x because rank 0 still
performs the final merge of all elements.

**Communication speedup**

Radix and sample improve at first, then lose speedup at higher process
counts. Smaller messages can help, but coordinating more processes adds
cost. Radix repeats its data exchanges four times, while bitonic needs
more exchange rounds as processes increase. Merge stays near 1x because
its final transfer still sends $N/2$ elements. A speedup below 1 means
communication is slower than with two processes. Communication time also
includes waiting, so it is not expected to follow the ideal line.

**Total speedup**

The runs use, at most, 32 processes per node on Grace. Runs
with $P \leq 32$ use one node, while larger runs use 32 processes per node. Communication between nodes goes over the network, adding costs
that can reduce the benefit from splitting the computation across more
processes. Radix and sample still improve after moving to multiple nodes.
Radix reaches its best total speedup of 11.31x at 256 processes, while
sample peaks at 14.57x with 128 processes, before both become slower.
Their all-to-all exchanges involve more processes as $P$ increases, which
can help explain this decline. Merge peaks at 3.86x with 256 processes,
then becomes slower at 512. Bitonic continues improving to its best
estimated speedup of 17.72x at 512 processes, the highest of the four in this plot. The direct bitonic measurements in Sections 4-5 give 17.05x. The difference comes from how total time is measured, and the direct measurements show very little improvement from 256 to 512 processes.

**Weak scaling: comp**

![Team weak scaling, comp_large](algos/plots/team_weak_comp_large.png)

The bottom row leaves out merge sort so the other curves are easier to see. Both N and P increase, keeping N/P = 2^17. Sample has relatively flat computation time, although ReverseSorted rises at 512 processes. Merge grows much more because rank 0 must merge all N elements, and N increases with P. Bitonic also takes longer because the number of exchange-and-merge rounds grows from 1 to 45. The local input size stays fixed, but each rank repeats the merge work more times. Sorted and ReverseSorted generally take less computation than Random for bitonic, sample, and merge. The size of this difference depends on the algorithm and process count; it is not always an order of magnitude. Radix varies less by input type because it uses the same four digit passes.

**Weak scaling: comm**

![Team weak scaling, comm](algos/plots/team_weak_comm.png)

Communication time generally increases as N and P increase. At 512 processes, radix and sample take more communication time than bitonic and merge. Their all-to-all exchanges can add overhead as more ranks participate, while bitonic exchanges with one partner in each round. MPI timings also include waiting, so the plots do not separate transfer costs from load imbalance. Input type still matters: sample communication at 512 processes is about 0.22 seconds for 1% perturbed and 0.40 seconds for ReverseSorted. The trends are similar across inputs, but the times are not the same.

**Weak scaling: total**

![Team weak scaling, total](algos/plots/team_weak_total.png)

For Merge sort, computation dominated total execution time at higher N and P, while for Bitonic, Sample, and Radix, communication dominated at higher N and P and becomes a greater bottleneck at larger scales. Radix sort also showed relatively little variation in total execution time across different input types. There was some variation with how algorithms behaved with different input types at small N and P. However, input type had less influence at larger scales as communication became the dominant factor. Merge sort showed the highest total execution times for random inputs by far. At the largest tested weak-scaling point, Bitonic had the lowest estimated total time for each input type, followed by Sample sort, except for ReverseSorted, where Merge sort is second. These comparisons are subject to the timing differences described at the start of this section.
