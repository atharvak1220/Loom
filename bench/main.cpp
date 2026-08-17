#include <benchmark/benchmark.h>

static void BM_Example(benchmark::State& state)
{
    for (auto _ : state)
    {
        int value = 1 + 1;

        benchmark::DoNotOptimize(value);
    }
}

BENCHMARK(BM_Example);

BENCHMARK_MAIN();