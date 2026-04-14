# DynExt

A dynamization framework that turns static data structures into concurrent,
dynamic ones via the shard/buffer/reconstruction model, plus an example
application (`dyn-fm-index`) that uses it to maintain a dynamic FM-index.

## Dependencies

Build requirements (Linux; tested with Ubuntu):

| Package          | Purpose                                | Debian/Ubuntu package |
|------------------|----------------------------------------|-----------------------|
| CMake ≥ 3.22     | build system                           | `cmake`               |
| g++ ≥ 12 (C++20) | compiler with C++20 + concepts support | `g++-12`              |
| OpenMP           | parallelism                            | `libomp-dev`          |
| GSL              | RNG / statistics                       | `libgsl-dev`          |
| Boost headers    | lockfree queue (used by thread pool)   | `libboost-dev`        |
| libcheck         | unit-test harness                      | `check`, `libsubunit-dev` |

The `dyn-fm-index` / `batch-fm-index` applications additionally require:

| Package     | Purpose                         | Debian/Ubuntu package |
|-------------|---------------------------------|-----------------------|
| spdlog ≥ 1.6 | logging                        | `libspdlog-dev`       |
| SDSL-lite   | succinct data structures        | `libsdsl-dev`         |
| divsufsort  | suffix array construction       | `libdivsufsort-dev`   |

The apps target also requires a C++23 compiler (std::jthread, std::format).
If any of the app dependencies are missing, the build emits a warning and
skips the `apps/` subdirectory — the core framework and its unit tests
still build.

`cxxopts` is vendored under `apps/dyn-fm-index/third_party/` and does not
need to be installed.

### Dependency Install (Ubuntu)

```sh
sudo apt install cmake g++-12 libomp-dev libgsl-dev libboost-dev \
                 check libsubunit-dev \
                 libspdlog-dev libsdsl-dev libdivsufsort-dev
```

## Build

```sh
mkdir build && cd build
cmake ..
make -j
```

Outputs land in:

- `bin/tests/` — framework unit tests 
- `bin/apps/`  — `dyn-fm-index`, `batch-fm-index`

Each test executable can be run directly and will report pass/fail counts
via libcheck:

```sh
./bin/tests/mutable_buffer_tests
./bin/tests/de_level_concurrent
# ...
```

## Running the example applications

Both indexers monitor a directory for incoming FASTA files and accept query
strings on stdin.

```sh
# Dynamic FM-index maintained via DynExt
./bin/apps/dyn-fm-index -r path/to/fasta-updates

# Batched re-indexing with double buffering (baseline)
./bin/apps/batch-fm-index -r path/to/fasta-updates
```

Pass `-l N` to restrict reported matches to those whose longest common
prefix is at least `N`.

## Layout

```
include/framework/  core dynamization framework
include/shard/      example shard implementations 
include/query/      example query implementations 
include/util/       shared utilities
external/           vendored third-party headers (BloomFilter, thread pool, ...)
tests/              libcheck-based unit tests
apps/dyn-fm-index/  example application
```
