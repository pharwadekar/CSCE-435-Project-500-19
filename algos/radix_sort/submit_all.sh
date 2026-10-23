#!/bin/bash
RUNS=3

mkdir -p runs

for P in 512 256 128 64 32 16 8 4 2; do
    if [ "$P" -le 32 ]; then
        nodes=1; per_node=$P
    else
        nodes=$((P / 32)); per_node=32
    fi
    for N in 262144 1048576 4194304 16777216 67108864; do
        for type in Sorted ReverseSorted Random 1_perc_perturbed; do
            for run in $(seq 1 $RUNS); do
                sbatch --nodes=$nodes --ntasks-per-node=$per_node --time=0:15:00 \
                    --job-name=rs-$N-$P-$type --output=runs/out_${N}_${P}_${type}.%j \
                    mpi.grace_job $N $P $type strong
            done
        done
    done
done
