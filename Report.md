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
- Sample Sort: A random sample of `p-1` elements is sorted. These will act as splitters/pivots that divide the data into `p` buckets. Each rank locally sorts (quicksort) its assigned bucket. Finally, the buckets are combined into the sorted data.
- Merge Sort: Each rank sorts its own elements (size N/P), then ranks merge their sorted blocks in pairs. Each round halves the number of active ranks and doubles the block size, until rank 0 holds all N elements in sorted order.
- Radix Sort: For each digit, each rank creates a local frequency and share them globally to create the global prefix sum which are used as starting positions. Then we go through this prefix sum to find what position to place each element, which gives us a sorted list at the end.

### 2b. Pseudocode for each parallel algorithm

- For MPI programs, include MPI calls you will use to coordinate between processes.

For all the implementations:
- N is the total number of elements.
- P is the number of MPI ranks.
- rank is the current process rank.
- Each rank initially holds N/P elements.
- All required input sizes are divisible by the required rank counts.

#### Common MPI Setup and Coordination
All four sorting algorithms will use MPI_Init to initialize MPI, MPI_Comm_rank to identify each process, and MPI_Comm_size to determine the total number of processes. Each process will generate its assigned portion of the input, and MPI_Barrier will synchronize processes before timing the sorting algorithm. During sorting, each implementation will use the communication calls described in its pseudocode, such as MPI_Sendrecv for bitonic sort, MPI_Alltoallv for sample and radix sort, and MPI_Send and MPI_Recv for merge sort. After sorting, MPI_Allgather will collect block boundaries to check global ordering, and MPI_Allreduce will combine correctness results across processes. Note that merge sort does not need MPI_Allgather and MPI_Allreduce, as rank 0 ends up holding the entire array and checks it directly. Finally, MPI_Finalize will end MPI execution.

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
local_data = generate N/P random elements

# Select local samples
local_samples = select samples from local_data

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

# Sort the bucket received by this rank
sort received_data with quicksort

# Check global ordering
local_min = minimum(received_data)
local_max = maximum(received_data)

MPI_Allgather(local_min, all_mins, ...)
MPI_Allgather(local_max, all_maxs, ...)

local_correct = check that rank boundaries are ordered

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

Using Caliper, we will measure the following parameters: total time, i.e. main minus data_init_runtime and correctness_check, time taken by sorting and processing of the data (comp_large), and time taken for communication between processes (comm). We will take into account the minimum, maximum, mean, sum, and variance of process times. We will use the slowest process time to normalize our plots and give separate values for the sum of process times and time elapsed. The tests will be performed thrice for each algorithm, and we will calculate the mean after verifying the correctness of the output values.


### 3a. Caliper instrumentation

Please use the caliper build `/scratch/group/csce-435-f26/Caliper/caliper/share/cmake/caliper`
(same as lab2 build.sh) to collect caliper files for each experiment you run.

Your Caliper annotations should result in the following calltree
(use `Thicket.tree()` to see the calltree):

```
main
|_ data_init_X      # X = runtime OR io
|_ comm
|    |_ comm_small
|    |_ comm_large
|_ comp
|    |_ comp_small
|    |_ comp_large
|_ correctness_check
```

Required region annotations:

- `main` - top-level main function.
  - `data_init_X` - the function where input data is generated or read in from file. Use _data_init_runtime_ if you are generating the data during the program, and _data_init_io_ if you are reading the data from a file.
  - `correctness_check` - function for checking the correctness of the algorithm output (e.g., checking if the resulting data is sorted).
  - `comm` - All communication-related functions in your algorithm should be nested under the `comm` region.
    - Inside the `comm` region, you should create regions to indicate how much data you are communicating (i.e., `comm_small` if you are sending or broadcasting a few values, `comm_large` if you are sending all of your local values).
    - Notice that auxillary functions like MPI_init are not under here.
  - `comp` - All computation functions within your algorithm should be nested under the `comp` region.
    - Inside the `comp` region, you should create regions to indicate how much data you are computing on (i.e., `comp_small` if you are sorting a few values like the splitters, `comp_large` if you are sorting values in the array).
    - Notice that auxillary functions like data_init are not under here.
  - `MPI_X` - You will also see MPI regions in the calltree if using the appropriate MPI profiling configuration (see **Builds/**). Examples shown below.

All functions will be called from `main` and most will be grouped under either `comm` or `comp` regions, representing communication and computation, respectively. You should be timing as many significant functions in your code as possible. **Do not** time print statements or other insignificant operations that may skew the performance measurements.

### **Nesting Code Regions Example** - all computation code regions should be nested in the "comp" parent code region as following:

```
CALI_MARK_BEGIN("comp");
CALI_MARK_BEGIN("comp_small");
sort_pivots(pivot_arr);
CALI_MARK_END("comp_small");
CALI_MARK_END("comp");

# Other non-computation code
...

CALI_MARK_BEGIN("comp");
CALI_MARK_BEGIN("comp_large");
sort_values(arr);
CALI_MARK_END("comp_large");
CALI_MARK_END("comp");
```

### **Calltree Example**:

```
# MPI Mergesort
4.695 main
├─ 0.001 MPI_Comm_dup
├─ 0.000 MPI_Finalize
├─ 0.000 MPI_Finalized
├─ 0.000 MPI_Init
├─ 0.000 MPI_Initialized
├─ 2.599 comm
│  ├─ 2.572 MPI_Barrier
│  └─ 0.027 comm_large
│     ├─ 0.011 MPI_Gather
│     └─ 0.016 MPI_Scatter
├─ 0.910 comp
│  └─ 0.909 comp_large
├─ 0.201 data_init_runtime
└─ 0.440 correctness_check
```

### 3b. Collect Metadata

Have the following code in your programs to collect metadata:

```
adiak::init(NULL);
adiak::launchdate();    // launch date of the job
adiak::libraries();     // Libraries used
adiak::cmdline();       // Command line used to launch the job
adiak::clustername();   // Name of the cluster
adiak::value("algorithm", algorithm); // The name of the algorithm you are using (e.g., "merge", "bitonic")
adiak::value("programming_model", programming_model); // e.g. "mpi"
adiak::value("data_type", data_type); // The datatype of input elements (e.g., double, int, float)
adiak::value("size_of_data_type", size_of_data_type); // sizeof(datatype) of input elements in bytes (e.g., 1, 2, 4)
adiak::value("input_size", input_size); // The number of elements in input dataset (1000)
adiak::value("input_type", input_type); // For sorting, this would be choices: ("Sorted", "ReverseSorted", "Random", "1_perc_perturbed")
adiak::value("num_procs", num_procs); // The number of processors (MPI ranks)
adiak::value("scalability", scalability); // The scalability of your algorithm. choices: ("strong", "weak")
adiak::value("group_num", group_number); // The number of your group (integer, e.g., 1, 10)
adiak::value("implementation_source", implementation_source); // Where you got the source code of your algorithm. choices: ("online", "ai", "handwritten").
```

They will show up in the `Thicket.metadata` if the caliper file is read into Thicket.

### **See the `Builds/` directory to find the correct Caliper configurations to get the performance metrics.** They will show up in the `Thicket.dataframe` when the Caliper file is read into Thicket.

### 3c. Calltrees

#### Merge Sort
Run on: N = 2^20, P = 4, Random, Avg time/rank (sec).
```
0.116 main
├─ 0.005 data_init_runtime
├─ 0.005 comm
│  ├─ 0.001 MPI_Barrier
│  └─ 0.004 comm_large
│     ├─ 0.001 MPI_Recv
│     └─ 0.004 MPI_Send
├─ 0.101 comp
│  └─ 0.101 comp_large
└─ 0.001 correctness_check
0.000 MPI_Finalize
0.000 MPI_Initialized
0.000 MPI_Finalized
0.071 MPI_Comm_dup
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
Run on Grace: N = 2^20, P = 4, type = Random, Avg time/rank (sec).

```text
0.287 main
├─ 0.000 MPI_Comm_dup
├─ 0.000 MPI_Finalize
├─ 0.000 MPI_Finalized
├─ 0.000 MPI_Initialized
├─ 0.000 MPI_Allreduce
├─ 0.063 MPI_Allreduce
├─ 0.014 comm
│  ├─ 0.012 comm_small
│  │  ├─ 0.001 MPI_Gather
│  │  ├─ 0.002 MPI_Bcast
│  │  ├─ 0.000 MPI_Alltoall
│  │  └─ 0.009 MPI_Allgather
│  └─ 0.001 comm_large
│     └─ 0.001 MPI_Alltoallv
├─ 0.196 comp
│  ├─ 0.196 comp_large
│  └─ 0.000 comp_small
├─ 0.011 data_init_runtime
└─ 0.001 correctness_check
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
For bitonic sort, `algos/bitonic_sort/submit_all.sh` submits the test combinations
and repeats automatically.

### 4c. Timing measurements

The evaluation includes minimum, maximum, and average time per process for
computation, communication, and total time. Total time excludes input generation
and correctness checks. Summed process time and variance are also recorded,
as described in Section 2c.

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

The below table shows the process timings for N=2^26 with 512 processes. Each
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

### 4f. Sample sort evalution

**Procedure.**
Sample sort was tested on Grace with inputs described in 4b. The program was built in Release mode, and runs with 64 or more processes used multiple nodes, with at most 32 processes per node. 

Input generation uses the team's `algos/shared_funcs.cpp`, the same as the other algorithms.

**Measurements.**
The `comp` region measures the computation performed by the algorithm, with `comp_large` capturing the main operations such as local sorting, partitioning elements into buckets, and sorting received elements. The `comm` region measures the total time spent on MPI communication, including both smaller collective operations (`comm_small`, such as `MPI_Bcast` and `MPI_Alltoall`) and large-scale data redistribution (`comm_large`, primarily `MPI_Alltoallv`). We report `comp_large` and `comm` to compare computation and communication costs, along with `total_time`, calculated by excluding data initialization and correctness checking from the overall runtime.

**Total time for the largest input.**
 The table below shows the total time for N = $2^{26}$. Best P is the process count with the lowest average runtime, and speedup is relative to the two-process time $T(2)$.


| Input type       | T(2), seconds | Best P | Best time, seconds | Best speedup | T(512), seconds |
| ---------------- | ------------- | ------ | ------------------ | ------------ | --------------- |
| Sorted           | 2.015355      | 32     | 0.125073           | 16.11        | 0.226981        |
| Random           | 6.245247      | 128    | 0.197516           | 31.62        | 0.238689        |
| ReverseSorted    | 1.639194      | 32     | 0.128537           | 12.75        | 0.374152        |
| 1% perturbed | 5.209676      | 128    | 0.165329           | 31.51        | 0.286539        |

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

The graphs below show computation time (`comp_large`), communication time (`comm`), and total time for radix sort.

**Computation.** Computation showed a clear downwards linear trend as the number of processors increased. However, one abnormality can be seen for the Reverse Sorted input at $P=64$, when the number of processes requires a second node, at which the computation time increases slightly.
Also, the Perturbed and Randomly generated inputs are noticeably slower than the Sorted and Reverse Sorted inputs. The initial local sort uses `std::sort`, a quicksort implementation, which can handle already ordered data efficiently, while random and perturbed data may require more element rearrangements. The input distribution also affects sample selection, pivot quality, and how evenly elements are distributed among buckets. These factors influence both the amount of sorting required after `MPI_Alltoallv` and the resulting computation time.

**Communication.** Communication shows two clear trends based on node boundaries. Analyzing for $N = 2^{26}$ and Random input:
- On a single node $(2 <= P <= 32)$, ranks communicate through shared memory. As process count increases, each rank sends smaller messages, so communication time drops from 0.0574 seconds at $P = 2$ down to 0.0187 seconds at $P = 32$.
- Across multiple nodes $(64 <= P <= 512)$, messages must travel over the InfiniBand network. Network latency and synchronization in `MPI_Alltoallv` and `comm_small` cause communication time to rise back up to 0.1135 seconds at 512 processes.

**Total time and speedup.** For $N = 2^{26}$ and Random input, total time is fastest at 128 processes (0.1975 seconds, giving a 31.62x speedup over $P = 2$). At 512 processes, computation takes only 239 ms, but the speedup is slightly worse, giving a 26.16x speedup over $P = 2$.

**Weak scaling.** In weak scaling ($N/P = 2^{17} = 131,072$ elements per process), computation stays relatively constant as the number of processes increased, except for Reverse Sorted input, which instead increased up to 12ms at 512 processes from 4ms at 2 processes. This increase may reflect additional overhead from coordinating work across more processes and nodes, along with variation in the sorting workload. However, communication increased significantly for number of processors greater than 32 due to the communication costs across nodes. Communication clearly dominates the runtime for runs with more than 32 processes. 

**Computation (comp_large): strong scaling across problem sizes**

![Sample comp_large, strong scaling](algos/sample_sort/analysis/plots/combined_strong_scaling_comp_large.png)

**Communication (comm): strong scaling across problem sizes**

![Sample comm, strong scaling](algos/sample_sort/analysis/plots/combined_strong_scaling_comm.png)

**Total algorithm time: strong scaling across problem sizes**

![Sample total time, strong scaling](algos/sample_sort/analysis/plots/combined_strong_scaling_total_time.png)

**Strong scaling speedup at $N = 2^{26}$**

![Sample strong scaling speedup](algos/sample_sort/analysis/plots/combined_speedup.png)

**Weak scaling with $N/P = 2^{17}$**

![Sample weak scaling](algos/sample_sort/analysis/plots/combined_weak_scaling.png)

### Merge sort figures and analysis

The graphs below show comp_large, comm and total time for merge sort, generated by the [analysis notebook](algos/merge_sort/analysis.ipynb); note the logarithmic scales on both axes. Speedup is calculated with T(2)/T(P), with the dashed line showing the ideal speedup of P/2. For weak scaling, no extra runs were needed: from the existing runs, I picked the five combinations where every process gets the same 2^17 elements, i.e. N = 2^18 at P = 2, 2^20 at P = 8, 2^22 at P = 32, 2^24 at P = 128 and 2^26 at P = 512.

**Computation**

![Merge comp_large, strong scaling](algos/merge_sort/plots/comp_large_strong.png)

In general, computation stops getting faster. Random at N = 2^26 is the clearest example; it drops significantly from 2.93 s at P = 2 to 1.17 s at P = 8, but then flattens out, staying at around 0.7-0.8 s from P = 32 onwards. This is because while the local std::sort shrinks with each P (that is, N/P), rank 0 still has to merge all N elements in the last round, no matter the amount of ranks, meaning computation hits a floor, as in Amdahl's law. 2^26 is however the most visible decrease and flattening, as 1% perturbed takes longer to flatten to the level of Sorted and ReverseSorted (at around P = 256 or P = 512), all the while Sorted and ReverseSorted remain relatively flat from about P = 16 at all sizes. This makes sense, as Sorted and ReverseSorted take little time to sort locally, unlike Random and 1% perturbed.

**Communication**

![Merge comm, strong scaling](algos/merge_sort/plots/comm_strong.png)

Unlike computation, comm behaves differently depending on N. With larger Ns, comm stays flat between Ps, that is about 0.1-0.15 s at 2^26. This is because all elements have to reach rank 0, which ends up receiving about N elements in total, no matter the P. For smaller Ns, comm time grows significantly with larger Ps, e.g. for N = 2^18, an increase from 0.9 ms to 76 ms. This is due to the increase in rounds (log2(P)) for each increase in P, each adding some overhead; at 2^18, communication takes longer than computation from about P = 32 onwards. Note also the significant jump for lower Ns from P = 32 to 64. This is because the processes are now split between two nodes rather than one, as some messages now have to go over the network, which is slower. At larger Ns, this matters little however, as large data transfers overshadow network latency. Lastly, 1% perturbed is an outlier at P = 2 (0.99 s vs 0.14 s for Random), as one rank finishes its local std::sort earlier and waits for its partner, which is essentially load imbalance. This is likely because std::sort handles outliers larger than all other values less efficiently, which only rank 0's half has.

**Total time**

![Merge total, strong scaling](algos/merge_sort/plots/total_strong.png)

Comparing the total graphs to comp and comm shows which of the two dominates. For smaller Ns, comm dominates at larger Ps, and at larger Ns, comp dominates. Furthermore, comm "overtakes" comp at varying Ps, which move with N and depend on the input type: for example, for Random, this happens at P = 32 for N = 2^18 and P = 128 for 2^22, while for Sorted and ReverseSorted it happens as early as P = 8 at 2^18, as their computation time is small to begin with. At 2^26, comp dominates for all input types, and at 2^24 for all but Sorted and ReverseSorted at P = 512.

**Speedup**

![Merge speedup at N=2^26](algos/merge_sort/plots/speedup.png)

Once again I use N = 2^26 as my baseline, as the largest N has the least noise. Here, only comp speedup comes close to the ideal P/2, and only up until about P = 8 (1% perturbed even goes slightly above it at P = 4 and 8, as its P = 2 time is inflated by the same load imbalance), after which it flattens out at between 1.7 (ReverseSorted) and 7.5 (1% perturbed). comm barely speeds up at all, staying around 1 for Random, Sorted and ReverseSorted, as rank 0 receives about N elements no matter the P. Curiously, 1% perturbed seemingly matches the ideal P/2 for comm, but only because its comm at P = 2 is inflated by the aforementioned load imbalance.

**Weak scaling**

![Merge weak scaling](algos/merge_sort/plots/weak.png)

For weak scaling, we zoom into the aforementioned constant 2^17 elements per process, where in theory the time should stay the same. However, Random's total time increases from 8.9 ms at P = 2 to 776 ms at P = 512. Notably, the increase is driven mostly by computation, which makes up 8.5 of 8.9 ms at P = 2 and 698 of 776 ms at P = 512. This makes sense, as every rank's local sort stays at 2^17 elements, but rank 0 still has to merge all N elements, and N grows along with the amount of processes.

**Differences between runs**

The three runs differ significantly for lower Ns, namely N = 2^18 and 2^20, by about 20%. These are short runs, only a few milliseconds, and are thus highly sensitive to noise from other jobs and the network writ large. However, at N = 2^26, they differ only by about 3% in total time, since these runs take up to a few seconds. This also explains why the curves for lower Ns are more erratic, while those for larger Ns are smoother.

## 6. Team Plots 

Make combined plots for all the algorithms so we can see the trends across algorithms 

  - For each of comp_large, comm, and total time:
    - Strong scaling time plots for random input type for the largest input size(1 plot - 4 lines each)
    - Strong scaling speedup plot for random input type for the largest input size (1 plots - 4 lines)
    - Weak scaling plots for all input types for all the input sizes(1 plot - 4 lines)

In total this is 18 plots: three strong-scaling time plots, three
strong-scaling speedup plots, and twelve weak-scaling plots. These are grouped
into five figures below. Each subplot compares all four algorithms.

For weak scaling, both the number of processes and the total problem size
increase, keeping N/P = 2^17 elements per process. Each of the three timing
regions has four subplots, one for each input type, with four algorithm lines
in every subplot. Each line uses all five problem sizes:

| MPI processes (P) | Total elements (N) | Elements per process (N/P) |
| ---: | ---: | ---: |
| 2 | 262,144 (2^18) | 131,072 |
| 8 | 1,048,576 (2^20) | 131,072 |
| 32 | 4,194,304 (2^22) | 131,072 |
| 128 | 16,777,216 (2^24) | 131,072 |
| 512 | 67,108,864 (2^26) | 131,072 |

Please include analysis and explanations for the trends observed in the plots.

All the graphs below were generated using the [team analysis notebook](algos/team_analysis.ipynb); note the logarithmic scales. Computation and communication times are the maximum time per rank, averaged over three runs. The team notebook estimates total time as main minus data_init_runtime and correctness_check, each taken as the maximum over all ranks. These maxima can come from different ranks, so their difference is not necessarily the maximum sorting time. Total-time comparisons and speedups below should therefore be treated as estimates. Bitonic Sections 4-5 use directly measured per-rank sorting times instead. Note however that the comm of sample and radix sort also includes the communication of their correctness checks, which bitonic and merge exclude. Strong scaling uses Random input at N = 2^26, while weak scaling uses the five combinations where N/P = 2^17, i.e. N = 2^18 at P = 2, 2^20 at P = 8, 2^22 at P = 32, 2^24 at P = 128 and 2^26 at P = 512.

**Strong scaling**

For Random input with N = 2^26, computation time decreases as more processes
are used because each process has fewer elements to sort. Radix and sample
have lower computation times at high process counts, while merge levels off
because rank 0 still performs the final merge. Bitonic continues to improve,
but the number of exchange-and-merge rounds increases from 1 at two processes
to 45 at 512 processes. This adds communication and limits the improvement.
At 512 processes, bitonic has lower measured communication time than radix
and sample, although their timings also include some correctness communication
as mentioned above. The estimated total-time graph places bitonic lowest at
256 and 512 processes. In the direct bitonic measurements from Section 4,
total time decreases from 2.951667 seconds at two processes to 0.173767 seconds
at 256 and 0.173068 seconds at 512. The last step improves by only about 0.4%,
and the ranges of the three runs overlap. For this input, increasing the
process count beyond 256 gives very little additional improvement.

![Team strong scaling](algos/plots/team_strong.png)

**Speedup**

![Team speedup](algos/plots/team_speedup.png)

Speedup is $T(2)/T(P)$, using Random input with $N = 2^{26}$.
Each algorithm is compared with its own two-process time, so its speedup
at $P = 2$ is 1. The dashed line shows ideal speedup of $P/2$.

**Computation speedup**

Radix and sample scale best, reaching 173.44x and 285.14x at 512 processes. Radix handles fewer elements per process in each digit pass. Sample sorts its local input and then its received bucket. Smaller sorts can reduce work per element, but the timings do not show exactly why sample goes above the ideal line. Bitonic reaches 96.91x, but needs more exchange and merge rounds as processes increase. Merge levels off near 4x because rank 0 still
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
with $P <=  32$ use one node, while $P > 32$ split P evenly between the min number of nodes. Communication between nodes goes over the network, adding costs
that can reduce the benefit from splitting the computation across more
processes. Radix and sample still improve after moving to multiple nodes.
Radix reaches its best total speedup of 12.84x at 128 processes, while
sample peaks at 30.29x with 256 processes, before both become slower.
Their all-to-all exchanges involve more processes as $P$ increases, which
can help explain this decline. Merge peaks at 3.86x with 256 processes,
then becomes slower at 512. Bitonic continues improving to its best
estimated speedup of 17.72x at 512 processes in the team plot. Its directly measured total speedup in Sections 4-5 is 17.05x; the difference comes from the timing methods described above.

**Weak scaling: comp**

![Team weak scaling, comp_large](algos/plots/team_weak_comp_large.png)

Sample sort maintained relatively consistent computation times as both \(N\) and \(P\) increased, while the other algorithms exhibited a more noticeable upward trend. Merge sort scaled the worst computationally, showing a particularly large increase in computation time at higher \(N\) and \(P\). Sample, Bitonic, and Merge sort also performed noticeably better (nearly an order of magnitude) on sorted and reverse-sorted inputs compared to random and perturbed inputs. Radix sort, on the other hand, appeared largely unaffected by input type, suggesting that its computational workload is less dependent on the initial ordering of the data.

**Weak scaling: comm**

![Team weak scaling, comm](algos/plots/team_weak_comm.png)

All four algorithms exhibited a similar upward trend in communication time as \(N\) and \(P\) increased. However, Radix and Sample sort generally had higher communication times than Bitonic and Merge sort. This suggests that Radix and Sample sort incur greater communication overhead during data exchange and redistribution as the number of processors increases. The curves are averages over three runs and do not show error bars, so they do not establish how much communication time varies between runs.

**Weak scaling: total**

![Team weak scaling, total](algos/plots/team_weak_total.png)


**Bitonic observation.** Keeping N/P = 2^17 gives each process the same number
of elements, but bitonic still needs more exchange-and-merge rounds. The five
process counts require 1, 6, 15, 28, and 45 rounds. Both computation and
communication therefore increase. In the direct Random-input measurements,
computation grows from 0.008202 to 0.030621 seconds, while total time grows
from 0.008758 to 0.173068 seconds between two and 512 processes. Bitonic does
not achieve constant weak-scaling time, even though its estimated total is
the lowest of the four algorithms at the final point in each team input plot.
Compared with merge sort, it avoids a final merge of all N elements on one
rank. Compared with radix and sample, it has lower measured communication at
512 processes, subject to the validation-timing difference noted above.

For Merge sort, computation dominated total execution time at higher \(N\) and \(P\), resulting in a larger increase in total time compared to the other algorithms. Computation also dominated for random inputs at smaller scales. In contrast, communication became the dominant component for Bitonic, Sample, and Radix sort as \(N\) and \(P\) increased, suggesting that communication overhead becomes a greater bottleneck at larger scales. Radix sort also showed relatively little variation in total execution time across different input types. For Bitonic and Sample sort, random and perturbed inputs resulted in higher total times at smaller scales compared to sorted and reverse-sorted inputs. However, input type had less influence at larger scales as communication became the dominant factor. Merge sort showed the highest total execution times for random inputs. At the largest tested weak-scaling point, Bitonic had the lowest estimated total time for each input type, followed by Sample sort. These comparisons are subject to the timing differences described at the start of this section.

## 7. Presentation

Please include the Plots from section 6 in your presentation. 


## 8. Final Report

Submit a zip named `TeamX.zip` where `X` is your team number. The zip should contain the following files:

- Algorithms: Directory of source code of your algorithms.
- Data: All `.cali` files used to generate the plots separated by algorithm/implementation.
- Jupyter notebook: The Jupyter notebook(s) used to generate the plots for the report.
- Report.md
