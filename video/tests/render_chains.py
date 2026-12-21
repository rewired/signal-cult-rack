"""Summarize SC_CHAIN_PROFILE traces. All timestamps are in GPU nanoseconds."""
import argparse
import csv
from collections import Counter, defaultdict
from dataclasses import dataclass
from pathlib import Path
from statistics import median

# A candidate still requires explicit intermediate rounding in a future shader.
# Blend+ can route, rescale or run several layers. SDF Boolean can transform
# operand coordinates. Color Source is a clear. None is a general 1:1 pass.
LOCAL = set("""
Pattern Grade Key Blend ColorRamp Curves ChannelSplit ChannelJoin VideoQuantizer
TransferFunction Coordinates Noise InterferenceField ColorSynth FieldOscillator
DistanceField
""".split())


@dataclass
class Request:
    parent: int
    module: int
    output: int
    dest: int
    port: int
    width: int
    height: int
    draws: int
    ns: int


def analyze(nodes, models, total):
    """Return exclusive times and connected single-consumer chains by outlet."""
    own = [n.ns for n in nodes]
    draws = [n.draws for n in nodes]
    uses = Counter((n.module, n.output) for n in nodes)
    blockers = set()
    outlets = defaultdict(set)
    for n in nodes:
        outlets[n.module].add(n.output)
    for i, n in enumerate(nodes):
        if not -1 <= n.parent < i:
            raise ValueError("invalid render stack")
        if n.parent >= 0:
            own[n.parent] -= n.ns
            draws[n.parent] -= n.draws
            # FM and sync need a prefix scan or history, even on a cached clock.
            if models[n.dest] == "FieldOscillator" and n.port in (1, 2):
                blockers.add(n.dest)
    if not nodes or total <= 0 or min(own) < 0 or sum(own) > total or min(draws) < 0:
        raise ValueError("invalid timing or pass accounting")
    active = {i for i, n in enumerate(nodes)
              if models[n.module] in LOCAL and draws[i] == 1
              and n.module not in blockers and n.width > 0 and n.height > 0}
    edges = {}
    for i in sorted(active):
        n = nodes[i]
        if n.parent not in active or uses[n.module, n.output] != 1:
            continue
        p = nodes[n.parent]
        if p.module != n.dest or (n.width, n.height) != (p.width, p.height):
            continue
        # Generators prepare input textures once for all outputs. A single
        # observed read can therefore have additional implicit consumers.
        if len(outlets[p.module]) > 1 and models[p.module] in {
                "FieldOscillator", "DistanceField", "InterferenceField", "Noise", "ColorSynth"}:
            continue
        # A ramp stop reads one center sample. Oscillator tables use phase UV.
        if models[p.module] == "ColorRamp" and n.port != 0:
            continue
        if models[p.module] == "FieldOscillator" and n.port == 6:
            continue
        edges[i] = n.parent

    # A pass feeding two consumers must stay materialized. Multiple inputs to
    # one consumer form one tree, charged once even at a join.
    groups = defaultdict(list)
    for i in sorted(set(edges) | set(edges.values())):
        root = i
        while root in edges:
            root = edges[root]
        groups[root].append(i)
    return own, groups, edges


def read_trace(path):
    models, frames = {}, []
    lines = path.read_text().splitlines()
    if not lines or lines[-1] != "PASS":
        raise ValueError(f"{path}: incomplete trace")
    width = None
    for line in lines:
        tag, *args = line.split()
        if tag == "WIDTH":
            width = int(args[0])
        elif tag == "MODEL":
            models[int(args[0])] = args[1]
        elif tag == "FRAME":
            if int(args[0]) != len(frames):
                raise ValueError(f"{path}: frame sequence")
            frames.append((int(args[1]), []))
        elif tag == "NODE":
            frames[-1][1].append(Request(*map(int, args)))
    expected, warmup = (16, 4) if width == 3840 else (60, 12)
    if len(frames) != expected or width not in (960, 1920, 3840):
        raise ValueError(f"{path}: unexpected workload")
    return width, models, frames[warmup:]


def summarize(path):
    width, models, frames = read_trace(path)
    costs = Counter()
    chains = Counter()
    eligible, totals, linear = [], [], []
    sizes = set()
    for elapsed, nodes in frames:
        # For export isolate the render from queue polling, packing and readback.
        roots = [n for n in nodes if n.parent == -1]
        if width == 3840:
            if len(roots) != 1:
                raise ValueError("expected one export root")
            elapsed = roots[0].ns
        sizes.update((n.width, n.height) for n in roots)
        own, groups, edges = analyze(nodes, models, elapsed)
        totals.append(elapsed)
        costs["Other"] += elapsed - sum(own)
        for i, n in enumerate(nodes):
            costs[models[n.module]] += own[i]
        eligible.append(sum(own[i] for group in groups.values() for i in group))
        inputs = Counter(edges.values())
        linear.append(sum(sum(own[i] for i in group) for group in groups.values()
                          if all(inputs[i] <= 1 for i in group)))

        def tree(i):
            children = [tree(j) for j in edges if edges[j] == i]
            label = f"{models[nodes[i].module]}[{nodes[i].output}]"
            if not children:
                return label
            source = children[0] if len(children) == 1 else "(" + " + ".join(children) + ")"
            return source + " -> " + label

        chains.update(sorted({tree(root) for root in groups}))

    scale = 1e6 * len(frames)
    total = sum(totals)
    name = path.name.removesuffix(".vcv.txt")
    return dict(patch=name, width=width, outputs=" ".join(f"{w}x{h}" for w,h in sorted(sizes)),
                frames=len(frames), mean_ms=total/scale, median_ms=median(totals)/1e6,
                eligible_ms=sum(eligible)/scale, percent=100*sum(eligible)/total,
                linear_percent=100*sum(linear)/total,
                chains=" | ".join(f"{k} ({v}/{len(frames)})" for k,v in chains.most_common())), costs


def stage_costs(lines, count, tag, names):
    """Sum repeated draws and instances per frame, retaining inactive frames."""
    frames = []
    for line in lines:
        if line.startswith("FRAME "):
            frames.append(Counter())
        elif line.startswith(tag + " "):
            _, stage, ns = line.split()
            if not frames or stage not in names or int(ns) < 0:
                raise ValueError(f"invalid {tag} interval")
            frames[-1][stage] += int(ns)
    frames = frames[-count:]
    if not any(frames):
        return
    for stage in names:
        ms = [frame[stage] / 1e6 for frame in frames]
        yield dict(stage=stage, mean_ms=sum(ms) / count, median_ms=median(ms))


def rupture_costs(lines, count):
    return stage_costs(lines, count, "RUPTURE", ("surface", "effect", "display", "history", "paper", "displayHistory"))


def fm_costs(lines, count):
    return stage_costs(lines, count, "BROKENFM", (
        "fm.seed", "fm.prefix", "fm.render", "fm.tap", "fm.history", "fm.persistence", "fm.mix"))


def cpu_costs(lines, count):
    return stage_costs(lines, count, "CPU", ("IslandRead", "IslandLabels"))


def draw_costs(lines, count):
    names = sorted({line.split()[1] for line in lines if line.startswith("DRAW gl.")})
    return stage_costs(lines, count, "DRAW", names)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("results", type=Path, nargs="+")
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    args.out.mkdir(exist_ok=True, parents=True)
    rows, detail, passes, fm, draws, cpu = [], [], [], [], [], []
    for folder in args.results:
        for path in sorted(folder.glob("*.vcv.txt")):
            row, costs = summarize(path)
            rows.append(row)
            lines = path.read_text().splitlines()
            for timing in cpu_costs(lines, row["frames"]):
                cpu.append(dict(patch=row["patch"], width=row["width"], **timing))
            for timing in draw_costs(lines, row["frames"]):
                draws.append(dict(patch=row["patch"], width=row["width"], **timing))
            for timing in fm_costs(lines, row["frames"]):
                fm.append(dict(patch=row["patch"], width=row["width"], **timing))
            for timing in rupture_costs(lines, row["frames"]):
                passes.append(dict(patch=row["patch"], width=row["width"], **timing))
            for model, ns in costs.most_common():
                detail.append(dict(patch=row["patch"], width=row["width"], model=model,
                                   self_ms=ns/1e6/row["frames"]))
    if not rows:
        parser.error("no .vcv.txt traces")
    for filename, data in [("chains.csv", rows), ("self.csv", detail),
                           ("rupture.csv", passes), ("broken_fm.csv", fm), ("draws.csv", draws), ("cpu.csv", cpu)]:
        if not data:
            continue
        with (args.out/filename).open("w", newline="", encoding="utf-8") as file:
            writer = csv.DictWriter(file, fieldnames=data[0].keys())
            writer.writeheader()
            writer.writerows(data)
    for width in sorted({r["width"] for r in rows}):
        corpus = [r for r in rows if r["width"] == width and
                  (width != 3840 or r["outputs"] == "3840x2160")]
        if not corpus:
            continue
        shares = [r["percent"] for r in corpus]
        print(width, len(corpus), "patches,", sum(x > 0 for x in shares),
              "with chains, median %.2f%%" % median(shares))


if __name__ == "__main__":
    main()
