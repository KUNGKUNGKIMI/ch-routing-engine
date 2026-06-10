// =============================================================================
// CH Benchmark — Comprehensive Production Benchmarking Suite
//
// Categories:
//   A. CH Query Latency (p50/p95/p99) — BM_CHQueryLatency
//   B. CH Query Throughput              — BM_CHQuery
//   C. Dijkstra Baseline                — BM_Dijkstra
//   D. CH vs Dijkstra Speedup           — BM_CHVsDijkstra
//   E. CH Settled Nodes                 — BM_CHSettledCounts
//   F. CH Construction                  — BM_CHConstruction
//   G. CCH Build Topology               — BM_CCHBuildTopology
//   H. CCH Customize Weights (full)     — BM_CCHCustomize
//   I. CCH Customize Linear             — BM_CCHCustomizeLinear
//   J. CCH Partial Customize            — BM_CCHPartialCustomize
//   K. CCH Query Latency                — BM_CCHQueryLatency
//   L. CCH Query Throughput             — BM_CCHQuery
//
// Scales: 100, 1k, 10k, 100k nodes (RoadLikeGraph)
// =============================================================================

#include <benchmark/benchmark.h>
#include "libch/cch/cch.h"
#include "libch/ch/contraction.h"
#include "libch/ch/node_ordering.h"
#include "libch/ch/query.h"
#include "libch/graph/dijkstra.h"
#include "libch/graph/graph.h"
#include "libch/util/graph_generator.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <limits>
#include <random>
#include <vector>

namespace {

using NodeId     = ch::Graph::NodeId;
using EdgeWeight = ch::Graph::EdgeWeight;
using EdgeId     = ch::Graph::EdgeId;
using Clock      = std::chrono::high_resolution_clock;

// ─────────────────────────────────────────────────────────────────────────────
//  Fixture helpers
// ─────────────────────────────────────────────────────────────────────────────

struct BenchFixture {
  ch::Graph                                    original;
  ch::OrderingResult                           ordering;
  ch::ContractionResult                        contract;
  std::vector<std::pair<NodeId, NodeId>>       pairs;
};

BenchFixture BuildFixture(int n, int num_pairs, unsigned seed) {
  BenchFixture fx;
  auto edges = ch::GraphGenerator::RoadLikeGraph(n, seed);
  fx.original.BuildFromEdgeList(edges);
  fx.ordering = ch::ComputeNodeOrder(fx.original);
  fx.contract = ch::ContractInOrder(fx.original, fx.ordering.order);

  std::mt19937 rng(seed + 1);
  std::uniform_int_distribution<NodeId> dist(0, static_cast<NodeId>(n - 1));
  fx.pairs.reserve(num_pairs);
  for (int i = 0; i < num_pairs; ++i) {
    NodeId s = dist(rng);
    NodeId t = dist(rng);
    while (t == s) t = dist(rng);
    fx.pairs.push_back({s, t});
  }
  return fx;
}

// Compute percentile from sorted samples
template <typename T>
T Percentile(const std::vector<T>& sorted, double p) {
  if (sorted.empty()) return T{};
  size_t idx = static_cast<size_t>(std::ceil(p * 0.01 * sorted.size())) - 1;
  return sorted[std::min(idx, sorted.size() - 1)];
}

// Extract edge weights from graph into a vector indexed by EdgeId
std::vector<EdgeWeight> ExtractWeights(const ch::Graph& g) {
  std::vector<EdgeWeight> wts(g.num_edges());
  for (NodeId u = 0; u < g.num_nodes(); ++u) {
    for (const auto& e : g.edges(u)) {
      wts[e.id] = e.weight;
    }
  }
  return wts;
}

// Generate partially modified weight vector (fraction of edges changed)
std::vector<EdgeWeight> PerturbWeights(const std::vector<EdgeWeight>& base,
                                        double fraction, unsigned seed) {
  auto wts = base;
  std::mt19937 rng(seed);
  std::uniform_real_distribution<double> fdist(0.0, 1.0);
  std::uniform_real_distribution<float> vdist(0.5f, 2.0f);

  for (size_t i = 0; i < wts.size(); ++i) {
    if (fdist(rng) < fraction) {
      wts[i] = base[i] * (0.5f + 1.5f * fdist(rng));
    }
  }
  return wts;
}

// Generate edge updates for PartialCustomize
std::vector<std::pair<EdgeId, EdgeWeight>> MakeEdgeUpdates(
    const std::vector<EdgeWeight>& base, double fraction, unsigned seed) {
  std::vector<std::pair<EdgeId, EdgeWeight>> updates;
  std::mt19937 rng(seed);
  std::uniform_real_distribution<double> fdist(0.0, 1.0);
  std::uniform_real_distribution<float> vdist(0.5f, 2.0f);

  for (EdgeId i = 0; i < static_cast<EdgeId>(base.size()); ++i) {
    if (fdist(rng) < fraction) {
      updates.push_back({i, base[i] * vdist(rng)});
    }
  }
  return updates;
}

}  // anonymous namespace

// ═════════════════════════════════════════════════════════════════════════════
// A. CH Query Latency — p50/p95/p99 per-query timing
// ═════════════════════════════════════════════════════════════════════════════

static void BM_CHQueryLatency(benchmark::State& state) {
  const int n = static_cast<int>(state.range(0));
  const int num_queries = 500;
  auto fx = BuildFixture(n, num_queries, 42);

  std::vector<double> latencies_us;
  latencies_us.reserve(num_queries * 10);  // across all iterations

  for (auto _ : state) {
    for (const auto& [s, t] : fx.pairs) {
      auto start = Clock::now();
      auto res = ch::CHQuery(fx.contract.contracted_graph,
                              fx.contract.shortcuts, s, t, fx.ordering.rank);
      auto end = Clock::now();
      benchmark::DoNotOptimize(res);

      double us = std::chrono::duration<double, std::micro>(end - start).count();
      latencies_us.push_back(us);
    }
  }

  // Compute percentiles
  std::sort(latencies_us.begin(), latencies_us.end());
  state.counters["p50_us"]  = Percentile(latencies_us, 50);
  state.counters["p95_us"]  = Percentile(latencies_us, 95);
  state.counters["p99_us"]  = Percentile(latencies_us, 99);
  state.counters["queries"] = static_cast<double>(latencies_us.size());
  state.counters["graph_nodes"] = n;
}
BENCHMARK(BM_CHQueryLatency)
    ->RangeMultiplier(10)
    ->Range(100, 100000)
    ->Unit(benchmark::kMicrosecond);

// ═════════════════════════════════════════════════════════════════════════════
// B. CH Query Throughput — batch query timing (1000 queries)
// ═════════════════════════════════════════════════════════════════════════════

static void BM_CHQuery(benchmark::State& state) {
  const int n = static_cast<int>(state.range(0));
  auto fx = BuildFixture(n, 1000, 42);

  for (auto _ : state) {
    for (const auto& [s, t] : fx.pairs) {
      auto res = ch::CHQuery(fx.contract.contracted_graph,
                             fx.contract.shortcuts, s, t, fx.ordering.rank);
      benchmark::DoNotOptimize(res);
    }
  }

  state.counters["graph_nodes"] = n;
  state.counters["batch_size"] = 1000;
}
BENCHMARK(BM_CHQuery)
    ->RangeMultiplier(10)
    ->Range(100, 100000)
    ->Unit(benchmark::kMillisecond);

// ═════════════════════════════════════════════════════════════════════════════
// C. Dijkstra Baseline Latency
// ═════════════════════════════════════════════════════════════════════════════

static void BM_Dijkstra(benchmark::State& state) {
  const int n = static_cast<int>(state.range(0));
  const int num_pairs = (n <= 10000) ? 100 : 50;  // fewer for large graphs
  auto fx = BuildFixture(n, num_pairs, 42);

  for (auto _ : state) {
    for (const auto& [s, t] : fx.pairs) {
      auto res = ch::DijkstraShortestPath(fx.original, s, t);
      benchmark::DoNotOptimize(res);
    }
  }

  state.counters["graph_nodes"] = n;
  state.counters["num_pairs"] = num_pairs;
}
BENCHMARK(BM_Dijkstra)
    ->RangeMultiplier(10)
    ->Range(100, 100000)
    ->Unit(benchmark::kMillisecond);

// ═════════════════════════════════════════════════════════════════════════════
// D. CH vs Dijkstra — Latency comparison on identical pairs
// ═════════════════════════════════════════════════════════════════════════════

static void BM_CHVsDijkstra(benchmark::State& state) {
  const int n = static_cast<int>(state.range(0));
  const int num_pairs = 100;
  auto fx = BuildFixture(n, num_pairs, 42);

  std::vector<double> ch_latencies_us, dij_latencies_us;
  ch_latencies_us.reserve(num_pairs * 5);
  dij_latencies_us.reserve(num_pairs * 5);

  for (auto _ : state) {
    // CH queries
    for (const auto& [s, t] : fx.pairs) {
      auto start = Clock::now();
      auto res = ch::CHQuery(fx.contract.contracted_graph,
                              fx.contract.shortcuts, s, t, fx.ordering.rank);
      auto end = Clock::now();
      benchmark::DoNotOptimize(res);
      ch_latencies_us.push_back(
          std::chrono::duration<double, std::micro>(end - start).count());
    }

    // Dijkstra queries on same pairs
    for (const auto& [s, t] : fx.pairs) {
      auto start = Clock::now();
      auto res = ch::DijkstraShortestPath(fx.original, s, t);
      auto end = Clock::now();
      benchmark::DoNotOptimize(res);
      dij_latencies_us.push_back(
          std::chrono::duration<double, std::micro>(end - start).count());
    }
  }

  // CH p50
  std::sort(ch_latencies_us.begin(), ch_latencies_us.end());
  double ch_p50 = Percentile(ch_latencies_us, 50);
  double ch_p99 = Percentile(ch_latencies_us, 99);

  // Dijkstra p50
  std::sort(dij_latencies_us.begin(), dij_latencies_us.end());
  double dij_p50 = Percentile(dij_latencies_us, 50);
  double dij_p99 = Percentile(dij_latencies_us, 99);

  state.counters["ch_p50_us"]    = ch_p50;
  state.counters["ch_p99_us"]    = ch_p99;
  state.counters["dijk_p50_us"]  = dij_p50;
  state.counters["dijk_p99_us"]  = dij_p99;
  state.counters["speedup_p50"]  = (dij_p50 > 0) ? (dij_p50 / ch_p50) : 0.0;
  state.counters["speedup_p99"]  = (dij_p99 > 0) ? (dij_p99 / ch_p99) : 0.0;
  state.counters["graph_nodes"]  = n;
}
BENCHMARK(BM_CHVsDijkstra)
    ->RangeMultiplier(10)
    ->Range(100, 100000)
    ->Unit(benchmark::kMicrosecond);

// ═════════════════════════════════════════════════════════════════════════════
// E. CH Settled Nodes — average nodes explored per query
// ═════════════════════════════════════════════════════════════════════════════

static void BM_CHSettledCounts(benchmark::State& state) {
  const int n = static_cast<int>(state.range(0));
  auto fx = BuildFixture(n, 500, 42);

  uint64_t total_settled = 0;
  uint64_t total_queries = 0;
  uint64_t max_settled = 0;
  uint64_t min_settled = std::numeric_limits<uint64_t>::max();

  for (auto _ : state) {
    for (const auto& [s, t] : fx.pairs) {
      auto res = ch::CHQuery(fx.contract.contracted_graph,
                             fx.contract.shortcuts, s, t, fx.ordering.rank);
      if (!res.path.empty()) {
        uint64_t settled = res.settled_forward + res.settled_backward;
        total_settled += settled;
        ++total_queries;
        max_settled = std::max(max_settled, settled);
        min_settled = std::min(min_settled, settled);
      }
    }
  }

  state.counters["avg_settled"]  = static_cast<double>(total_settled) /
                                   std::max(total_queries, uint64_t{1});
  state.counters["max_settled"]  = static_cast<double>(max_settled);
  state.counters["min_settled"]  = static_cast<double>(
      min_settled == std::numeric_limits<uint64_t>::max() ? 0 : min_settled);
  state.counters["queries"]      = static_cast<double>(total_queries);
  state.counters["graph_nodes"]  = n;
}
BENCHMARK(BM_CHSettledCounts)
    ->RangeMultiplier(10)
    ->Range(100, 100000)
    ->Unit(benchmark::kMillisecond);

// ═════════════════════════════════════════════════════════════════════════════
// F. CH Construction — node ordering + contraction time
// ═════════════════════════════════════════════════════════════════════════════

static void BM_CHConstruction(benchmark::State& state) {
  const int n = static_cast<int>(state.range(0));
  auto edges = ch::GraphGenerator::RoadLikeGraph(n, 42);
  ch::Graph original;
  original.BuildFromEdgeList(edges);

  double total_order_ms = 0;
  double total_contract_ms = 0;
  uint64_t total_shortcuts = 0;
  int iter_count = 0;

  for (auto _ : state) {
    auto t1 = Clock::now();
    auto ordering = ch::ComputeNodeOrder(original);
    auto t2 = Clock::now();
    auto contract = ch::ContractInOrder(original, ordering.order);
    auto t3 = Clock::now();
    benchmark::DoNotOptimize(contract);

    total_order_ms += std::chrono::duration<double, std::milli>(t2 - t1).count();
    total_contract_ms += std::chrono::duration<double, std::milli>(t3 - t2).count();
    total_shortcuts += contract.shortcuts.size();
    ++iter_count;
  }

  state.counters["order_ms"]       = total_order_ms / iter_count;
  state.counters["contract_ms"]    = total_contract_ms / iter_count;
  state.counters["total_ms"]       = (total_order_ms + total_contract_ms) / iter_count;
  state.counters["shortcuts"]      = static_cast<double>(total_shortcuts) / iter_count;
  state.counters["graph_nodes"]    = n;
  state.counters["graph_edges"]    = static_cast<double>(original.num_edges());
}
BENCHMARK(BM_CHConstruction)
    ->RangeMultiplier(10)
    ->Range(100, 10000)  // Contraction is expensive; 100k takes too long
    ->Unit(benchmark::kMillisecond);

// ═════════════════════════════════════════════════════════════════════════════
// G. CCH Build Topology — time to build the weight-independent topology
// ═════════════════════════════════════════════════════════════════════════════

static void BM_CCHBuildTopology(benchmark::State& state) {
  const int n = static_cast<int>(state.range(0));
  auto edges = ch::GraphGenerator::RoadLikeGraph(n, 42);
  ch::Graph original;
  original.BuildFromEdgeList(edges);

  auto ordering = ch::ComputeNodeOrder(original);

  double total_ms = 0;
  int iter_count = 0;

  for (auto _ : state) {
    ch::CCH cch;
    auto start = Clock::now();
    cch.BuildTopology(original, ordering.order);
    auto end = Clock::now();
    benchmark::DoNotOptimize(cch);

    total_ms += std::chrono::duration<double, std::milli>(end - start).count();
    ++iter_count;
  }

  state.counters["topology_ms"]  = total_ms / iter_count;
  state.counters["shortcuts"]    = 0.0;  // not extracted here, use BM_CHConstruction
  state.counters["graph_nodes"]  = n;
}
BENCHMARK(BM_CCHBuildTopology)
    ->RangeMultiplier(10)
    ->Range(100, 10000)
    ->Unit(benchmark::kMillisecond);

// ═════════════════════════════════════════════════════════════════════════════
// H. CCH Customize Weights — full weight rebuild (from scratch)
// ═════════════════════════════════════════════════════════════════════════════

static void BM_CCHCustomize(benchmark::State& state) {
  const int n = static_cast<int>(state.range(0));
  auto edges = ch::GraphGenerator::RoadLikeGraph(n, 42);
  ch::Graph original;
  original.BuildFromEdgeList(edges);

  auto ordering = ch::ComputeNodeOrder(original);
  ch::CCH cch;
  cch.BuildTopology(original, ordering.order);

  auto base_weights = ExtractWeights(original);
  auto new_weights  = PerturbWeights(base_weights, 1.0, 99);  // 100% change

  double total_ms = 0;
  int iter_count = 0;

  for (auto _ : state) {
    auto start = Clock::now();
    cch.CustomizeWeights(new_weights);
    auto end = Clock::now();
    benchmark::DoNotOptimize(cch);

    total_ms += std::chrono::duration<double, std::milli>(end - start).count();
    ++iter_count;
  }

  state.counters["customize_ms"]  = total_ms / iter_count;
  state.counters["graph_nodes"]   = n;
  state.counters["graph_edges"]   = static_cast<double>(original.num_edges());
}
BENCHMARK(BM_CCHCustomize)
    ->RangeMultiplier(10)
    ->Range(100, 10000)
    ->Unit(benchmark::kMillisecond);

// ═════════════════════════════════════════════════════════════════════════════
// I. CCH Customize Linear — O(|shortcuts|) weight propagation
// ═════════════════════════════════════════════════════════════════════════════

static void BM_CCHCustomizeLinear(benchmark::State& state) {
  const int n = static_cast<int>(state.range(0));
  auto edges = ch::GraphGenerator::RoadLikeGraph(n, 42);
  ch::Graph original;
  original.BuildFromEdgeList(edges);

  auto ordering = ch::ComputeNodeOrder(original);
  ch::CCH cch;
  cch.BuildTopology(original, ordering.order);

  auto base_weights = ExtractWeights(original);
  cch.CustomizeWeights(base_weights);  // initial customization

  auto new_weights = PerturbWeights(base_weights, 1.0, 99);  // 100% change

  double total_ms = 0;
  int iter_count = 0;

  for (auto _ : state) {
    auto start = Clock::now();
    cch.CustomizeWeightsLinear(new_weights);
    auto end = Clock::now();
    benchmark::DoNotOptimize(cch);

    total_ms += std::chrono::duration<double, std::milli>(end - start).count();
    ++iter_count;
  }

  state.counters["customize_linear_ms"] = total_ms / iter_count;
  state.counters["graph_nodes"]         = n;
  state.counters["graph_edges"]         = static_cast<double>(original.num_edges());
  state.counters["num_shortcuts"]       = static_cast<double>(cch.shortcuts().size());
}
BENCHMARK(BM_CCHCustomizeLinear)
    ->RangeMultiplier(10)
    ->Range(100, 10000)
    ->Unit(benchmark::kMillisecond);

// ═════════════════════════════════════════════════════════════════════════════
// J. CCH Partial Customize — update only fraction of edges
// ═════════════════════════════════════════════════════════════════════════════

static void BM_CCHPartialCustomize(benchmark::State& state) {
  const int n = static_cast<int>(state.range(0));
  const double fraction = state.range(1) / 100.0;  // percentage as fraction
  auto edges = ch::GraphGenerator::RoadLikeGraph(n, 42);
  ch::Graph original;
  original.BuildFromEdgeList(edges);

  auto ordering = ch::ComputeNodeOrder(original);
  ch::CCH cch;
  cch.BuildTopology(original, ordering.order);

  auto base_weights = ExtractWeights(original);
  cch.CustomizeWeights(base_weights);

  auto updates = MakeEdgeUpdates(base_weights, fraction, 99);

  double total_ms = 0;
  int iter_count = 0;

  for (auto _ : state) {
    auto start = Clock::now();
    cch.PartialCustomize(updates);
    auto end = Clock::now();
    benchmark::DoNotOptimize(cch);

    total_ms += std::chrono::duration<double, std::milli>(end - start).count();
    ++iter_count;
  }

  state.counters["partial_customize_ms"] = total_ms / iter_count;
  state.counters["fraction_changed"]     = fraction * 100.0;
  state.counters["num_updates"]          = static_cast<double>(updates.size());
  state.counters["graph_nodes"]          = n;
}
// Range(0) = graph size, Range(1) = percentage of edges changed (1%, 10%, 50%)
BENCHMARK(BM_CCHPartialCustomize)
    ->ArgsProduct({
        benchmark::CreateRange(100, 10000, 10),  // graph sizes
        {1, 10, 50}                               // fraction percentages
    })
    ->Unit(benchmark::kMillisecond);

// ═════════════════════════════════════════════════════════════════════════════
// K. CCH Query Latency — p50/p95/p99 for CCH queries
// ═════════════════════════════════════════════════════════════════════════════

static void BM_CCHQueryLatency(benchmark::State& state) {
  const int n = static_cast<int>(state.range(0));
  const int num_queries = 500;

  auto edges = ch::GraphGenerator::RoadLikeGraph(n, 42);
  ch::Graph original;
  original.BuildFromEdgeList(edges);

  auto ordering = ch::ComputeNodeOrder(original);
  ch::CCH cch;
  cch.BuildTopology(original, ordering.order);
  cch.CustomizeWeights(ExtractWeights(original));

  // Generate random pairs
  std::vector<std::pair<NodeId, NodeId>> pairs;
  std::mt19937 rng(43);
  std::uniform_int_distribution<NodeId> dist(0, static_cast<NodeId>(n - 1));
  pairs.reserve(num_queries);
  for (int i = 0; i < num_queries; ++i) {
    NodeId s = dist(rng);
    NodeId t = dist(rng);
    while (t == s) t = dist(rng);
    pairs.push_back({s, t});
  }

  std::vector<double> latencies_us;
  latencies_us.reserve(num_queries * 10);

  for (auto _ : state) {
    for (const auto& [s, t] : pairs) {
      auto start = Clock::now();
      auto res = cch.Query(s, t);
      auto end = Clock::now();
      benchmark::DoNotOptimize(res);

      double us = std::chrono::duration<double, std::micro>(end - start).count();
      latencies_us.push_back(us);
    }
  }

  std::sort(latencies_us.begin(), latencies_us.end());
  state.counters["p50_us"]       = Percentile(latencies_us, 50);
  state.counters["p95_us"]       = Percentile(latencies_us, 95);
  state.counters["p99_us"]       = Percentile(latencies_us, 99);
  state.counters["queries"]      = static_cast<double>(latencies_us.size());
  state.counters["graph_nodes"]  = n;
}
BENCHMARK(BM_CCHQueryLatency)
    ->RangeMultiplier(10)
    ->Range(100, 100000)
    ->Unit(benchmark::kMicrosecond);

// ═════════════════════════════════════════════════════════════════════════════
// L. CCH Query Throughput — batch CCH queries
// ═════════════════════════════════════════════════════════════════════════════

static void BM_CCHQuery(benchmark::State& state) {
  const int n = static_cast<int>(state.range(0));
  const int batch_size = 1000;

  auto edges = ch::GraphGenerator::RoadLikeGraph(n, 42);
  ch::Graph original;
  original.BuildFromEdgeList(edges);

  auto ordering = ch::ComputeNodeOrder(original);
  ch::CCH cch;
  cch.BuildTopology(original, ordering.order);
  cch.CustomizeWeights(ExtractWeights(original));

  // Generate pairs
  std::vector<std::pair<NodeId, NodeId>> pairs;
  std::mt19937 rng(43);
  std::uniform_int_distribution<NodeId> dist(0, static_cast<NodeId>(n - 1));
  pairs.reserve(batch_size);
  for (int i = 0; i < batch_size; ++i) {
    NodeId s = dist(rng);
    NodeId t = dist(rng);
    while (t == s) t = dist(rng);
    pairs.push_back({s, t});
  }

  for (auto _ : state) {
    for (const auto& [s, t] : pairs) {
      auto res = cch.Query(s, t);
      benchmark::DoNotOptimize(res);
    }
  }

  state.counters["graph_nodes"] = n;
  state.counters["batch_size"]  = batch_size;
}
BENCHMARK(BM_CCHQuery)
    ->RangeMultiplier(10)
    ->Range(100, 100000)
    ->Unit(benchmark::kMillisecond);

// ═════════════════════════════════════════════════════════════════════════════
// M. CCH Customize + Query — end-to-end update-then-query cycle
// ═════════════════════════════════════════════════════════════════════════════

static void BM_CCHEndToEnd(benchmark::State& state) {
  const int n = static_cast<int>(state.range(0));
  const int num_cycles = 5;

  auto edges = ch::GraphGenerator::RoadLikeGraph(n, 42);
  ch::Graph original;
  original.BuildFromEdgeList(edges);

  auto ordering = ch::ComputeNodeOrder(original);
  ch::CCH cch;
  cch.BuildTopology(original, ordering.order);

  auto base_weights = ExtractWeights(original);
  cch.CustomizeWeights(base_weights);

  // Pre-generate weight variants
  std::vector<std::vector<EdgeWeight>> weight_variants;
  for (int i = 0; i < num_cycles; ++i) {
    weight_variants.push_back(PerturbWeights(base_weights, 0.3, 100 + i));
  }

  // Pre-generate query pairs
  std::mt19937 rng(43);
  std::uniform_int_distribution<NodeId> dist(0, static_cast<NodeId>(n - 1));
  std::vector<std::pair<NodeId, NodeId>> pairs;
  for (int i = 0; i < 50; ++i) {
    NodeId s = dist(rng);
    NodeId t = dist(rng);
    while (t == s) t = dist(rng);
    pairs.push_back({s, t});
  }

  double total_customize_ms = 0;
  double total_query_us = 0;
  int total_queries = 0;

  for (auto _ : state) {
    for (const auto& wts : weight_variants) {
      auto t1 = Clock::now();
      cch.CustomizeWeightsLinear(wts);
      auto t2 = Clock::now();
      total_customize_ms += std::chrono::duration<double, std::milli>(t2 - t1).count();

      for (const auto& [s, t] : pairs) {
        auto t3 = Clock::now();
        auto res = cch.Query(s, t);
        auto t4 = Clock::now();
        benchmark::DoNotOptimize(res);
        total_query_us += std::chrono::duration<double, std::micro>(t4 - t3).count();
        ++total_queries;
      }
    }
  }

  state.counters["avg_customize_ms"] = total_customize_ms / (state.iterations() * num_cycles);
  state.counters["avg_query_us"] = total_queries > 0 ? total_query_us / total_queries : 0.0;
  state.counters["graph_nodes"] = n;
}
BENCHMARK(BM_CCHEndToEnd)
    ->RangeMultiplier(10)
    ->Range(100, 10000)
    ->Unit(benchmark::kMillisecond);
