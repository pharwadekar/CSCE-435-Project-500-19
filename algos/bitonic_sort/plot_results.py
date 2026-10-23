"""Section 4 statistics and Section 5 figures from successful Grace runs."""
import argparse
from pathlib import Path
import numpy as np
import pandas as pd
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

SIZES = [2**e for e in (18, 20, 22, 24, 26)]
RANKS = [2**e for e in range(1, 10)]
TYPES = ["Sorted", "Random", "ReverseSorted", "1_perc_perturbed"]
METRICS = ["comp_large", "comm", "total"]


def analyze(results, output):
    output.mkdir(parents=True, exist_ok=True)
    samples = []
    for path in sorted(results.glob("*.csv")):
        if not path.with_suffix(".done").exists():
            continue
        if not path.with_suffix(".cali").is_file():
            raise ValueError(f"Missing Caliper profile: {path}")
        frame = pd.read_csv(path)
        if frame.empty or not (frame.version.eq(2).all() and frame.correct.eq(1).all()):
            raise ValueError(f"Failed or incompatible run: {path}")
        n, p, kind = frame.iloc[0][["N", "P", "input_type"]]
        if not (frame.N.eq(n).all() and frame.P.eq(p).all() and frame.input_type.eq(kind).all()):
            raise ValueError(f"Mixed metadata: {path}")
        if len(frame) != p or sorted(frame['rank']) != list(range(p)):
            raise ValueError(f"Incomplete rank samples: {path}")
        if n not in SIZES or p not in RANKS or kind not in TYPES:
            continue  # e.g. smoke tests
        values = frame[METRICS].to_numpy()
        if not np.isfinite(values).all() or (values <= 0).any():
            raise ValueError(f"Invalid times: {path}")
        for metric in METRICS:
            x = frame[metric]
            samples.append(dict(file=path.name, N=n, P=p, input_type=kind,
                                metric=metric, min=x.min(), max=x.max(),
                                avg=x.mean(), sum=x.sum(), variance=x.var(ddof=0)))
    if not samples:
        raise ValueError("No completed benchmark runs; run the Grace jobs first.")
    runs = pd.DataFrame(samples)
    runs.to_csv(output / "per_run_statistics.csv", index=False)
    keys = ["N", "P", "input_type", "metric"]
    counts = runs.groupby(keys).size()
    problems = []
    for n in SIZES:
        for p in RANKS:
            for kind in TYPES:
                for metric in METRICS:
                    count = counts.get((n, p, kind, metric), 0)
                    if count != 3:
                        problems.append(f"N={n}, P={p}, {kind}, {metric}: {count}/3 runs")
    if problems:
        (output / "coverage_errors.txt").write_text('\n'.join(problems) + '\n')
        raise ValueError(f"Incomplete or duplicate campaign: see {output / 'coverage_errors.txt'}")
    (output / "coverage_errors.txt").unlink(missing_ok=True)
    summary = runs.groupby(keys)[["min", "max", "avg", "sum", "variance"]].mean().reset_index()
    summary.to_csv(output / "summary.csv", index=False)
    plt.rcParams.update({"figure.figsize": (7.5, 4.6), "font.size": 10})

    def draw(data, metric, title, filename, speedup=False, weak=False):
        fig, ax = plt.subplots()
        for kind in TYPES:
            line = data[data.input_type == kind].sort_values("P")
            y = line['max'].to_numpy()
            if speedup:
                y = y[0] / y
            ax.plot(line.P, y, marker='o', label=kind.replace('_', ' '))
        ps = sorted(data.P.unique())
        ax.set_xscale('log', base=2)
        ax.set_xticks(ps, [str(p) for p in ps])
        if speedup:
            ax.plot(ps, np.array(ps)/2, '--', color='gray', label='Ideal P/2')
        else:
            ax.set_yscale('log')
        ax.set(xlabel='MPI ranks (P)', ylabel='Speedup T(2)/T(P)' if speedup else
               'Mean of three per-run maximum rank times (s)', title=title)
        if weak:
            ax.set_xlabel('MPI ranks (P); N = P × 2¹⁷')
        ax.grid(True, which='both', alpha=.25)
        ax.legend(fontsize=8)
        fig.tight_layout()
        fig.savefig(output / filename, dpi=180)
        plt.close(fig)

    for metric in METRICS:
        subset = summary[summary.metric == metric]
        for n in SIZES:
            draw(subset[subset.N == n], metric, f'Bitonic {metric}: strong scaling, N=2^{n.bit_length()-1}',
                 f'{metric}_strong_{n}.png')
        draw(subset[subset.N == SIZES[-1]], metric, f'Bitonic {metric}: speedup, N=2^26',
             f'{metric}_speedup.png', speedup=True)
        draw(subset[subset.N == subset.P * 2**17], metric, f'Bitonic {metric}: weak scaling',
             f'{metric}_weak.png', weak=True)
    gallery = ['# Bitonic sort measured figures', '',
               'Each point is the mean of three maximum-rank times.', '']
    for metric in METRICS:
        for suffix in [*(f'strong_{n}' for n in SIZES), 'speedup', 'weak']:
            name = f'{metric}_{suffix}.png'
            gallery.extend([f'![{metric} {suffix}]({name})', ''])
    (output / 'figures.md').write_text('\n'.join(gallery), encoding='utf-8')
    print(f'Validated 540 runs; wrote statistics and 21 plots to {output}')
    return summary


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--results', type=Path, default=Path('results'))
    parser.add_argument('--output', type=Path, default=Path('plots'))
    args = parser.parse_args()
    analyze(args.results, args.output)
