# what REAPER asked for in each second (? = are there names, N36 = the name of note 36, L, U = lists)
import itertools, sys
for t, g in itertools.groupby(open(sys.argv[1]).read().split("\n")[:-1], lambda l: l.split(" s ")[0]): print("  at", t, " ".join(l.split(" s ", 1)[1] for l in g)[:700])
