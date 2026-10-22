#!/bin/bash

set -u

if [ "$#" -ne 1 ]; then
    echo "Usage: $0 <scalability>"
    exit 1
fi

SCALABILITY=$1

SIZES=(
    65536
    262144
    1048576
    4194304
    16777216
    67108864
    268435456
)

TYPES=(
    "Sorted"
    "Random"
    "ReverseSorted"
    "1_perc_perturbed"
)

PROCESSES=(2 4 8 16 32 64 128 256 512 1024)

mkdir -p logs

SUBMITTED=0
FAILED=0

for N in "${SIZES[@]}"; do
    for TYPE in "${TYPES[@]}"; do
        for P in "${PROCESSES[@]}"; do

            # Calculate nodes required for 48 processes per node.
            NODES=$(( (P + 47) / 48 ))

            echo "Submitting: N=$N, P=$P, Type=$TYPE"

            if sbatch \
                --nodes="$NODES" \
                --ntasks-per-node=48 \
                mpi.grace_job \
                "$N" "$P" "$TYPE" "$SCALABILITY"; then
                ((SUBMITTED+=1))
            else
                ((FAILED+=1))
                echo "FAILED: N=$N, P=$P, Type=$TYPE"
            fi

        done
    done
done

echo
echo "Submission complete."
echo "Successfully submitted: $SUBMITTED"
echo "Failed submissions:     $FAILED"
echo "Total experiments:      280"
