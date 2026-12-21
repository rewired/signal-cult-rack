import unittest

from render_chains import Request, analyze, rupture_costs, fm_costs, draw_costs, cpu_costs


def node(parent, module, dest, port=0, draws=1, ns=10, output=0, width=64):
    return Request(parent, module, output, dest, port, width, 32, draws, ns)


class RenderChains(unittest.TestCase):
    def setUp(self):
        self.models = {1: "Pattern", 2: "Grade", 3: "Blend", 4: "Noise"}

    def test_oscillator_scan(self):
        lines = ["FRAME 0 42", "DRAW gl.ScanPrefix 500", "FRAME 1 40",
                 "DRAW gl.ScanPrefix 10", "BROKENFM fm.prefix 80",
                 "DRAW gl.ScanPrefix 20", "FRAME 2 50", "DRAW gl.OscillatorClock 40"]
        costs = {r["stage"]: r["mean_ms"] for r in draw_costs(lines, 2)}
        self.assertEqual(costs, {"gl.ScanPrefix": 15e-6, "gl.OscillatorClock": 20e-6})

    def test_island_host_intervals(self):
        lines = ["FRAME 0 42", "CPU IslandRead 200", "CPU IslandLabels 700",
                 "DRAW gl.IslandReadAndLabel 1000", "FRAME 1 50"]
        self.assertEqual([r["mean_ms"] for r in cpu_costs(lines, 2)], [0.0001, 0.00035])
        self.assertEqual([r["mean_ms"] for r in draw_costs(lines, 2)], [0.0005])

    def test_procedural_cache_misses(self):
        lines = ["FRAME 0 1000", "RUPTURE surface 10", "RUPTURE paper 120",
                 "RUPTURE surface 20", "DRAW gl.VoronoiSeeds 50", "FRAME 1 800",
                 "RUPTURE surface 30", "DRAW gl.Voronoi 80"]
        costs = {r["stage"]: r["mean_ms"] for r in rupture_costs(lines, 2)}
        self.assertEqual(costs["paper"], 60e-6)
        self.assertEqual(costs["surface"], 30e-6)
        draws = {r["stage"]: r["mean_ms"] for r in draw_costs(lines, 2)}
        self.assertEqual(draws["gl.VoronoiSeeds"], 25e-6)

    def test_linear(self):
        nodes = [node(-1, 3, 0, draws=3, ns=60), node(0, 2, 3, draws=2, ns=35), node(1, 1, 2)]
        own, groups, edges = analyze(nodes, self.models, 80)
        self.assertEqual(own, [25, 25, 10])
        self.assertEqual(dict(groups), {0: [0, 1, 2]})
        self.assertEqual(edges, {1: 0, 2: 1})

    def test_two_inputs_count_join_once(self):
        nodes = [node(-1, 3, 0, draws=3, ns=50), node(0, 1, 3), node(0, 4, 3, 1)]
        own, groups, _ = analyze(nodes, self.models, 70)
        self.assertEqual(sum(own[i] for i in groups[0]), 50)

    def test_shared_outlet_including_cached_read(self):
        nodes = [node(-1, 2, 0, draws=2, ns=40), node(0, 1, 2), node(-1, 1, 0, draws=0)]
        self.assertFalse(analyze(nodes, self.models, 70)[2])
        nodes[-1].output = 1
        self.assertEqual(analyze(nodes, self.models, 70)[2], {1: 0})

    def test_boundaries(self):
        for model, port in [("FieldOscillator", 6), ("FieldOscillator", 2),
                            ("ColorRamp", 4), ("SdfBoolean", 0), ("Transform", 0),
                            ("Feedback", 0), ("Mesh", 0), ("BlendPlus", 0)]:
            nodes = [node(-1, 2, 0, draws=2, ns=40), node(0, 1, 2, port)]
            self.assertFalse(analyze(nodes, {**self.models, 2: model}, 50)[2], model)
        for draws, width in [(0, 64), (2, 64), (1, 128)]:
            nodes = [node(-1, 2, 0, draws=draws+1, ns=40), node(0, 1, 2, draws=draws, width=width)]
            self.assertFalse(analyze(nodes, self.models, 50)[2])

    def test_shared_preparation_across_oscillator_outputs(self):
        nodes = [node(-1, 3, 0, draws=3, ns=50), node(0, 2, 3, draws=2, ns=25),
                 node(1, 1, 2), node(-1, 2, 0, output=1)]
        models = {**self.models, 2: "FieldOscillator"}
        self.assertEqual(analyze(nodes, models, 70)[2], {1: 0})
        nodes[2].port = 2
        self.assertFalse(analyze(nodes, models, 70)[2])

    def test_rupture_combined_and_separate_outputs(self):
        lines = ["FRAME 0 1000", "RUPTURE displayHistory 300",
                 "FRAME 1 1000", "RUPTURE display 200", "RUPTURE history 180"]
        costs = {r["stage"]: r["mean_ms"] for r in rupture_costs(lines, 2)}
        self.assertEqual(costs["displayHistory"], 150e-6)
        self.assertEqual(costs["display"], 100e-6)
        self.assertEqual(costs["history"], 90e-6)

    def test_rupture_instances_and_warmup(self):
        lines = ["FRAME 0 9000000", "RUPTURE effect 8000000", "FRAME 1 4000000",
                 "RUPTURE effect 1000000", "RUPTURE effect 2000000", "FRAME 2 300000"]
        costs = list(rupture_costs(lines, 2))
        self.assertEqual(costs[1], dict(stage="effect", mean_ms=1.5, median_ms=1.5))
        self.assertEqual(costs[2]["mean_ms"], 0)
        self.assertEqual(list(rupture_costs(["FRAME 1 4000000"], 1)), [])

    def test_fm_prefix_levels_and_idle_frames(self):
        lines = ["FRAME 0 9000000", "BROKENFM fm.prefix 8000000", "FRAME 1 4000000",
                 "BROKENFM fm.prefix 1200000", "BROKENFM fm.prefix 800000",
                 "BROKENFM fm.render 500000", "FRAME 2 300000"]
        costs = {r["stage"]: r["mean_ms"] for r in fm_costs(lines, 2)}
        self.assertEqual(costs["fm.prefix"], 1.)
        self.assertEqual(costs["fm.render"], .25)
        self.assertEqual(costs["fm.history"], 0.)
        self.assertEqual(list(rupture_costs(lines, 2)), [])

    def test_invalid_span(self):
        with self.assertRaises(ValueError):
            analyze([node(-1, 2, 0), node(0, 1, 2, ns=20)], self.models, 30)


if __name__ == "__main__":
    unittest.main()
