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
BITS = 8
R = 2^BITS
NUM_PASSES = 32 / BITS

Allocate:
local_hist[R], all_hists[P][R]
send_vals, send_pos (local_size each)
recv_vals, recv_pos (local_size each)
send_counts[P], recv_counts[P], send_displs[P], recv_displs[P]

MPI_Barrier(MPI_COMM_WORLD)

for pass = 0; pass < NUM_PASSES; pass++:
    shift = pass * BITS

    local_hist[0..R-1] = 0
    for each x in local_array:
        digit = (x >> shift) & (R - 1)
        local_hist[digit]++

    MPI_Allgather(
        local_hist, R, MPI_INT,
        all_hists, R, MPI_INT,
        MPI_COMM_WORLD
    )

    running = 0
    for d = 0; d < R; d++:
        for r = 0; r < P; r++:
            start[r][d] = running
            running += all_hists[r][d]

    next_pos[0..R-1] = start[rank][0..R-1]
    send_counts[0..P-1] = 0
    for each x in local_array:
        digit = (x >> shift) & (R - 1)
        pos = next_pos[digit]++
        dest = pos / local_size
        send_counts[dest]++
        Record (x, pos) with its destination dest

    Group (x, pos) by destination rank into send_vals and send_pos
    Calc send_displs from send_counts

    MPI_Alltoall(
        send_counts, 1, MPI_INT,
        recv_counts, 1, MPI_INT,
        MPI_COMM_WORLD
    )
    
    Calc recv_displs from recv_counts

    MPI_Alltoallv(
        send_vals, send_counts, send_displs, MPI_UINT32_T,
        recv_vals, recv_counts, recv_displs, MPI_UINT32_T,
        MPI_COMM_WORLD
    )
    MPI_Alltoallv(
        send_pos, send_counts, send_displs, MPI_UINT32_T,
        recv_pos, recv_counts, recv_displs, MPI_UINT32_T,
        MPI_COMM_WORLD
    )

    for i = 0; i < local_size; i++:
        local_array[recv_pos[i] - rank * local_size] = recv_vals[i]


Check if array is sorted
MPI_Allgather()
MPI_Allreduce() 

MPI_Finalize()
```

### 2c. Evaluation plan - what and how will you measure and compare

The four sorting algorithms will be evaluated under identical input conditions and performance criteria.

#### Input Sizes and Types

- **Input sizes:** 2^16, 2^18, 2^20, 2^22, 2^24, 2^26, and 2^28 elements.
- **Input types:** Sorted, Random, ReverseSorted, and 1% perturbed.
- **MPI processes:** 2, 4, 8, 16, 32, 64, 128, 256, 512, and 1024.

Each implementation will use the same datasets, random seeds, and datatype.

#### Strong Scaling

The input sizes will remain constant while the number of MPI processes increases. The speed and relative speedups will be measured relative to the run on two processes. This will measure the ability of each algorithm to benefit from additional processes and where it is constrained by communications costs.

#### Weak Scaling

Input size and the number of MPI processes will both increase, but the number of elements per process will be kept constant. Each configuration provides 2^15 elements per process:

| MPI Processes | Total Input Size |
| --- | --- |
| 2 | 2^16 |
| 8 | 2^18 |
| 32 | 2^20 |
| 128 | 2^22 |
| 512 | 2^24 |

We will do this comparison of each of the algorithms and inputs based on the size of the problem and number of processes.

#### Measurements and Comparison

Using Caliper, we will measure the following parameters: time taken by the total program execution (main), time taken by sorting and processing of the data (comp_large), and time taken for communication between processes (comm). We will take into account the minimum, maximum, mean, sum, and variance of process times. We will use the slowest process time to normalize our plots and give separate values for the sum of process times and time elapsed. The tests will be performed thrice for each algorithm, and we will calculate the mean after verifying the correctness of the output values.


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

## 4. Performance evaluation

Include detailed analysis of computation performance, communication performance.
Include figures and explanation of your analysis.

### 4a. Vary the following parameters

For input_size's:

- 2^16, 2^18, 2^20, 2^22, 2^24, 2^26, 2^28

For input_type's:

- Sorted, Random, Reverse sorted, 1%perturbed

MPI: num_procs:

- 2, 4, 8, 16, 32, 64, 128, 256, 512, 1024

This should result in 4x7x10=280 Caliper files for your MPI experiments.

### 4b. Hints for performance analysis

To automate running a set of experiments, parameterize your program.

- input_type: "Sorted" could generate a sorted input to pass into your algorithms
- algorithm: You can have a switch statement that calls the different algorithms and sets the Adiak variables accordingly
- num_procs: How many MPI ranks you are using

When your program works with these parameters, you can write a shell script
that will run a for loop over the parameters above (e.g., on 64 processors,
perform runs that invoke algorithm2 for Sorted, ReverseSorted, and Random data).

### 4c. You should measure the following performance metrics

- `Time`
  - Min time/rank
  - Max time/rank
  - Avg time/rank
  - Total time
  - Variance time/rank

## 5. Presentation

Plots for the presentation should be as follows:

- For each implementation:
  - For each of comp_large, comm, and main:
    - Strong scaling plots for each input_size with lines for input_type (7 plots - 4 lines each)
    - Strong scaling speedup plot for each input_type (4 plots)
    - Weak scaling plots for each input_type (4 plots)

Analyze these plots and choose a subset to present and explain in your presentation.

## 6. Final Report

Submit a zip named `TeamX.zip` where `X` is your team number. The zip should contain the following files:

- Algorithms: Directory of source code of your algorithms.
- Data: All `.cali` files used to generate the plots separated by algorithm/implementation.
- Jupyter notebook: The Jupyter notebook(s) used to generate the plots for the report.
- Report.md
