#include <benchmark/benchmark.h>

#include <cstddef>
#include <string>
#include <type_traits>
#include <utility>

#include "prometheus/counter.h"
#include "prometheus/family.h"
#include "prometheus/labels.h"
#include "prometheus/registry.h"

namespace {

template <typename T, typename = void>
struct HasSetMaxSeries : std::false_type {};
template <typename T>
struct HasSetMaxSeries<
    T, std::void_t<decltype(std::declval<T&>().SetMaxSeries(std::size_t{}))>>
    : std::true_type {};

template <typename F>
bool TrySetMaxSeries(F& family, std::size_t max_series) {
  if constexpr (HasSetMaxSeries<F>::value) {
    family.SetMaxSeries(max_series);
    return true;
  }
  return false;
}

}  // namespace

static void BM_Family_AddExistingSeries(benchmark::State& state) {
  using prometheus::BuildCounter;
  using prometheus::Labels;
  using prometheus::Registry;
  Registry registry;
  auto& family =
      BuildCounter().Name("benchmark_counter").Help("").Register(registry);
  const auto labels = Labels{{"method", "GET"}, {"status", "200"}};
  family.Add(labels);

  for (auto _ : state) {
    benchmark::DoNotOptimize(family.Add(labels));
  }
}
BENCHMARK(BM_Family_AddExistingSeries);

static void BM_Family_AddNewSeries(benchmark::State& state) {
  using prometheus::BuildCounter;
  using prometheus::Labels;
  using prometheus::Registry;
  Registry registry;
  auto& family =
      BuildCounter().Name("benchmark_counter").Help("").Register(registry);

  std::size_t i = 0;
  for (auto _ : state) {
    benchmark::DoNotOptimize(
        family.Add(Labels{{"value", std::to_string(i++)}}));
  }
}
BENCHMARK(BM_Family_AddNewSeries);

static void BM_Family_AddNewSeriesCapped(benchmark::State& state) {
  using prometheus::BuildCounter;
  using prometheus::Labels;
  using prometheus::Registry;
  Registry registry;
  auto& family =
      BuildCounter().Name("benchmark_counter").Help("").Register(registry);
  if (!TrySetMaxSeries(family, static_cast<std::size_t>(1) << 40)) {
    state.SkipWithError("SetMaxSeries not supported");
    return;
  }

  std::size_t i = 0;
  for (auto _ : state) {
    benchmark::DoNotOptimize(
        family.Add(Labels{{"value", std::to_string(i++)}}));
  }
}
BENCHMARK(BM_Family_AddNewSeriesCapped);

static void BM_Family_AddOverflowSeries(benchmark::State& state) {
  using prometheus::BuildCounter;
  using prometheus::Labels;
  using prometheus::Registry;
  Registry registry;
  auto& family =
      BuildCounter().Name("benchmark_counter").Help("").Register(registry);
  if (!TrySetMaxSeries(family, 100)) {
    state.SkipWithError("SetMaxSeries not supported");
    return;
  }
  for (std::size_t i = 0; i < 100; i++) {
    family.Add(Labels{{"value", std::to_string(i)}});
  }

  std::size_t i = 100;
  for (auto _ : state) {
    benchmark::DoNotOptimize(
        family.Add(Labels{{"value", std::to_string(i++)}}));
  }
}
BENCHMARK(BM_Family_AddOverflowSeries);
