#!/bin/bash
# submit_all.sh - Automated benchmark submission script for Radix Sort on Grace
# Usage:
#   ./submit_all.sh strong   # Submit all strong scaling benchmarks (default)
#   ./submit_all.sh weak     # Submit all weak scaling benchmarks
#   ./submit_all.sh all      # Submit both strong and weak scaling benchmarks

set -euo pipefail

MODE="${1:-strong}"
RUNS=3

SIZES=(
    262144
    1048576
    4194304
    16777216
    67108864
)

TYPES=(
    "Sorted"
    "ReverseSorted"
    "Random"
    "1_perc_perturbed"
)

PROCESSES=(512 256 128 64 32 16 8 4 2)

submit_experiment() {
    local N=$1
    local P=$2
    local type=$3
    local scal=$4

    local nodes
    local per_node
    if [ "$P" -le 32 ]; then
        nodes=1
        per_node=$P
    else
        nodes=$((P / 32))
        per_node=32
    fi

    for run in $(seq 1 "$RUNS"); do
        sbatch --nodes="$nodes" --ntasks-per-node="$per_node" --time=0:15:00 \
            --job-name="rs-${N}-${P}-${type}" \
            --output="out_${N}_${P}_${type}_${scal}_run${run}.%j" \
            mpi.grace_job "$N" "$P" "$type" "$scal"
    done
}

echo "=========================================================="
echo " Submitting Radix Sort Benchmarks to SLURM (Mode: $MODE)"
echo "=========================================================="

if [ "$MODE" = "strong" ] || [ "$MODE" = "all" ]; then
    echo "Submitting Strong Scaling experiments..."
    for P in "${PROCESSES[@]}"; do
        for N in "${SIZES[@]}"; do
            for type in "${TYPES[@]}"; do
                echo "  -> Submitting N=$N, P=$P, type=$type (strong, x$RUNS)"
                submit_experiment "$N" "$P" "$type" "strong"
            done
        done
    done
fi

if [ "$MODE" = "weak" ] || [ "$MODE" = "all" ]; then
    echo "Submitting Weak Scaling experiments..."
    # 2^17 (131072) elements per process
    WEAK_CONFIGS=(
        "2 262144"
        "8 1048576"
        "32 4194304"
        "128 16777216"
        "512 67108864"
    )
    for cfg in "${WEAK_CONFIGS[@]}"; do
        read -r P N <<< "$cfg"
        for type in "${TYPES[@]}"; do
            echo "  -> Submitting Weak: N=$N, P=$P, type=$type (weak, x$RUNS)"
            submit_experiment "$N" "$P" "$type" "weak"
        done
    done
fi

echo "=========================================================="
echo " All requested jobs submitted to SLURM queue."
echo " Track your jobs with: squeue -u \$USER"
echo "=========================================================="
