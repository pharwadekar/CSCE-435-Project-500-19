#!/bin/bash
set -euo pipefail

executable=${1:-./build/bitonic_sort}
for ranks in 1 2 4 8; do
    for input_type in Sorted ReverseSorted Random 1_perc_perturbed; do
        for input_size in "$ranks" 120 65536; do
            mpirun --oversubscribe -np "$ranks" "$executable" "$input_size" "$input_type"
        done
    done
done

for invalid_size in 0 -1 2147483648; do
    if mpirun -np 1 "$executable" "$invalid_size" Random; then
        echo "Unexpected success for invalid N=$invalid_size" >&2
        exit 1
    fi
done
if mpirun --oversubscribe -np 3 "$executable" 120 Random; then
    echo "Unexpected success for a non-power-of-two rank count" >&2
    exit 1
fi
if mpirun -np 2 "$executable" 3 Random; then
    echo "Unexpected success for indivisible N" >&2
    exit 1
fi
if mpirun -np 1 "$executable" 100 Unknown; then
    echo "Unexpected success for an unknown input type" >&2
    exit 1
fi
if mpirun -np 1 "$executable" 100 Random invalid; then
    echo "Unexpected success for an unknown scalability label" >&2
    exit 1
fi
echo "All correctness and argument checks passed"
