#include <atomic>
#include <chrono>
#include <cstddef>
#include <iostream>
#include <ranges>
#include <thread>

#include <cxxopts.hpp>

#include <framework/DynamicExtension.h>
#include <framework/reconstruction/TieringPolicy.h>
#include <framework/scheduling/FIFOScheduler.h>

#include "Logger.hpp"
#include "common.hpp"
#include "dyn-fm-index.hpp"
#include "fastx_iterator.hpp"


using namespace std::chrono;
using namespace std::chrono_literals;


using shard_type = fm_index_shard<record_type>;
using query_type = fm_index_exact_match_interface<shard_type>;


// we expose reference facing iterator to simplify sync with query
bio::fastx_inotify_iterator<bio::fasta_input_iterator>* IN_REF = nullptr;


std::atomic_int i_count = 0;
std::atomic_bool index_done{false};


template <typename DE>
struct index_loop {
  static const int TIMEOUT = 5;

  std::string name;
  DE& de;

  index_loop(std::string aname, DE& ade) : name{std::move(aname)}, de{ade} {}

  void operator()() {
    auto log = spdlog::get("dyn-fm-index");

    bio::fastx_inotify_iterator<bio::fasta_input_iterator> in(name, TIMEOUT, true);
    bio::fastx_inotify_iterator<bio::fasta_input_iterator> end;

    IN_REF = &in;

    int count = 0;
    int tries = 0;

    for (; in != end; ++in) {
      if (std::get<1>(*in).empty()) {
        break;
      }

      auto start = steady_clock::now();

      record_type rec{std::get<0>(*in), normalize_string(std::get<1>(*in))};

      tries = 0;

      while (de.insert(rec) == 0) {
        std::this_thread::sleep_for(1000ms);
        tries++;
      } // while

      auto end = steady_clock::now();
      auto elapsed = duration_cast<microseconds>(end - start);

      i_count.fetch_add(1, std::memory_order_relaxed);
      count++;

      log->info("{} added to the index with {} retries", std::get<0>(*in), tries);
      // std::cerr << count << " " << elapsed.count() << "\n";
    }

    index_done.store(true, std::memory_order_release);
    IN_REF = nullptr;

    log->info("indexing thread done...");
  }
};


template <typename DE>
struct query_loop {
  DE& de;
  int lcp_min = 0;

  query_loop(int alcp_min, DE& ade) : lcp_min{alcp_min}, de{ade} {}

  void operator()() {
    auto log = spdlog::get("dyn-fm-index");
    log->info("ready for queries...");

    auto start = steady_clock::now();
    auto check = start;

    constexpr int batch_size = 2500;
    int q_count = 0;

    std::string s;

    while (std::cin >> s && std::cin && !std::cin.eof()) {
      if (index_done.load(std::memory_order_acquire) == true) {
        break;
      }

      q_count++;

      auto p{s};
      auto res = de.query(std::move(s)).get();

      if (q_count % batch_size == 0) {
        auto end = steady_clock::now();

        auto elapsed = duration_cast<microseconds>(end - check);
        double thr_l = (1000.0 * batch_size) / elapsed.count();

        elapsed = duration_cast<microseconds>(end - start);
        double thr_g = (1000.0 * q_count) / elapsed.count();

        if (!res.empty()) {
          std::cerr << elapsed.count() << " " << q_count << " " << i_count.load(std::memory_order_relaxed) << " " << thr_g
                    << " " << thr_l << " " << res.begin()->second << " " << res.size() << "\n";
        }

        check = end;
      }
    }

    log->info("query thread done...");

    if (IN_REF != nullptr)
      IN_REF->set_timeout(0);
  } // operator()
};


auto main(int argc, char* argv[]) -> int {
  Logger::init();
  auto log = spdlog::stdout_color_mt("dyn-fm-index");

  std::string rname;
  int lcp_min = 0;

  try {
    cxxopts::Options options(argv[0]);

    options.add_options()("r,reference", "directory with reference sequences", cxxopts::value<std::string>(rname))(
        "l,lcp", "report matches with lcp greater or equal", cxxopts::value<int>(lcp_min)->default_value("0"));

    auto opt_res = options.parse(argc, argv);

    if (!opt_res.count("reference") || opt_res.count("help")) {
      std::cout << options.help() << std::endl;
      return 0;
    }

    if (!opt_res.unmatched().empty())
      throw cxxopts::exceptions::exception("Unrecognized options");
  } catch (const cxxopts::exceptions::exception& e) {
    log->error("{}", e.what());
    return -1;
  }


  constexpr int buffer_size = 128;
  constexpr int scale_factor = 8;

  std::unique_ptr<de::ReconstructionPolicy<shard_type, query_type>> policy =
      std::make_unique<de::TieringPolicy<shard_type, query_type>>(scale_factor, buffer_size, 0);

  auto config =
      de::DEConfiguration<shard_type, query_type, de::DeletePolicy::TOMBSTONE, de::FIFOScheduler>{std::move(policy)};

  config.buffer_size = buffer_size;
  config.buffer_flush_trigger = buffer_size;
  config.recon_l0_capacity = scale_factor;

  auto de = de::DynamicExtension<shard_type, query_type, de::DeletePolicy::TOMBSTONE, de::FIFOScheduler>{
      std::move(config), 1};

  std::jthread ti(index_loop{rname, de});
  std::jthread tq(query_loop{lcp_min, de});

  return 0;
}
