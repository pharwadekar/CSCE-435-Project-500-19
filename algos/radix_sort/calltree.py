import sys
import thicket as th


if len(sys.argv) != 2:
    sys.exit("Usage: python3 calltree.py <profile.cali>")

profile = th.Thicket.from_caliperreader(sys.argv[1], disable_tqdm=True)
tree = profile.tree(
    metric_column="Avg time/rank",
    indices=(profile.metadata.index[0],),
)
print(tree)

with open("calltree.txt", "w", encoding="utf-8") as output:
    output.write(tree + "\n")
