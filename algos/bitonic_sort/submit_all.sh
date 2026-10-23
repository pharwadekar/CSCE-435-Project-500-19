#!/bin/bash
# Same placement as merge sort: at most 32 ranks per node.
set -euo pipefail
cd -- "$(dirname -- "${BASH_SOURCE[0]}")"
if [[ ${1:-} != --dry-run && $# != 0 ]]; then
    echo "Usage: bash submit_all.sh [--dry-run]" >&2; exit 1
fi
mkdir -p logs "${RESULTS_DIR:-results}"
for P in 512 256 128 64 32 16 8 4 2; do
    nodes=$(((P + 31) / 32))
    per_node=$((P < 32 ? P : 32))
    for N in 262144 1048576 4194304 16777216 67108864; do
        for type in Sorted ReverseSorted Random 1_perc_perturbed; do
            for run in 1 2 3; do
                args=(--nodes="$nodes" --ntasks="$P" --ntasks-per-node="$per_node"
                      --time=0:10:00 --job-name="bs-$N-$P-$type"
                      --output="logs/bs-$N-$P-$type-r$run.%j.out"
                      mpi.grace_job "$N" "$P" "$type" strong "$run")
                if [[ ${1:-} == --dry-run ]]; then
                    printf 'sbatch '; printf '%q ' "${args[@]}"; printf '\n'
                else
                    sbatch "${args[@]}"
                fi
            done
        done
    done
done
