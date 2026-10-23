#!/bin/bash
set -euo pipefail

module load GCC/11.3.0
module load GCC/12.2.0
module load NVHPC/22.7-CUDA-11.7.0
module load OpenMPI/4.1.4
module load CMake/3.12.1
module load GCCcore/12.2.0
module load PAPI/7.0.1

source_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
mkdir -p "$source_dir/build"
cd "$source_dir/build"
cmake \
    -DCMAKE_BUILD_TYPE=Release \
    -Dcaliper_DIR="${caliper_DIR:-/scratch/group/csce-435-f26/caliper-openmpi/share/cmake/caliper}" \
    -Dadiak_DIR="${adiak_DIR:-/scratch/group/csce-435-f26/Adiak/adiak/lib/cmake/adiak}" \
    "$source_dir"
cmake --build . --parallel
cp "$source_dir/build/radix_sort" "$source_dir/radix_sort"
