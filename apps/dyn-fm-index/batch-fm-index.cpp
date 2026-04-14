#include <atomic>
#include <chrono>
#include <cstddef>
#include <iostream>
#include <thread>

#include <cxxopts.hpp>

#include "Logger.hpp"
#include "common.hpp"
#include "fastx_iterator.hpp"

#include <sdsl/suffix_arrays.hpp>
#include <sdsl/suffix_array_algorithm.hpp>


using namespace std::chrono;


sdsl::csa_wt<> fm_index[2];
std::atomic_int query_pos{-1};

std::atomic_int i_count = 0;
std::atomic_bool index_done{false};


// we expose reference facing iterator to simplify sync with query
bio::fastx_inotify_iterator<bio::fasta_input_iterator>* IN_REF = nullptr;


struct query_loop {
  int lcp_min = 0;

  query_loop(int alcp_min) : lcp_min{alcp_min} { }

  auto operator()() -> void {
    auto log = spdlog::get("batch-fm-index");
    log->info("ready for queries...");

    auto start = steady_clock::now();
    auto check = start;

    constexpr int batch_size = 2500;
    int q_count = 0;

    std::string s;
    std::vector<std::size_t> out;

    int old_pos = -1;

    while (std::cin >> s && std::cin && !std::cin.eof()) {
      if (index_done.load(std::memory_order_acquire) == true) {
        break;
      }

      int pos = query_pos.load(std::memory_order_acquire);

      if ((pos < 0) || (fm_index[pos].size() == 0)) {
        continue;
      }

      q_count++;

      if (pos != old_pos) {
        log->info("querying on slot {} with {}...", pos, s);
        old_pos = pos;
      }

      out.clear();

      auto res = fm_index_search(fm_index[pos], s, std::back_inserter(out), lcp_min);

      if (q_count % batch_size == 0) {
        auto end = steady_clock::now();

        auto elapsed = duration_cast<microseconds>(end - check);
        double thr_l = (1000.0 * batch_size) / elapsed.count();

        elapsed = duration_cast<microseconds>(end - start);
        double thr_g = (1000.0 * q_count) / elapsed.count();

        std::cerr << elapsed.count() << " "
                  << q_count << " " << i_count.load() << " " << thr_g << " " << thr_l << " "
                  << res << " " << out.size() << "\n";

        check = end;
      }
    }

    log->info("query thread done...");

    if (IN_REF != nullptr) {
      IN_REF->set_timeout(0);
    }
  }
};


struct index_loop {
  static const int TIMEOUT = 5;

  std::string name;

  index_loop(std::string aname) : name{std::move(aname)} {}

  void operator()() {
    auto log = spdlog::get("batch-fm-index");

    bio::fastx_inotify_iterator<bio::fasta_input_iterator> in(name, TIMEOUT, true);
    bio::fastx_inotify_iterator<bio::fasta_input_iterator> end;

    IN_REF = &in;

    int count = 0;

    int curr_pos = 0;
    std::string curr_file = "";

    std::string subT = "";

    auto index_routine = [&] {
      log->info("indexing on slot {}...", curr_pos);

      auto start = steady_clock::now();

      std::string T = "";

      if (fm_index[1 - curr_pos].size() > 0) {
        T = sdsl::extract(fm_index[1 - curr_pos], 0, fm_index[1 - curr_pos].size() - 2);
      }

      T += subT;

      sdsl::construct_im(fm_index[curr_pos], T.c_str(), 1);

      query_pos.store(curr_pos, std::memory_order_release);
      curr_pos = 1 - curr_pos;

      auto end = steady_clock::now();
      auto elapsed = duration_cast<microseconds>(end - start);

      log->info("{} batch indexed", curr_file);
      i_count.store(count);
      //std::cerr << count << " " << elapsed.count() << "\n";
    };

    for (; in != end; ++in) {
      auto& seq = std::get<1>(*in);

      if (seq.empty()) { break; }

      if (curr_file != in.current_file()) {
        if (!subT.empty()) {
          index_routine();
          subT = "";
        }
        curr_file = in.current_file();
      }

      subT += normalize_string(seq);
      count++;
    }

    index_routine();

    index_done.store(true, std::memory_order_release);
    IN_REF = nullptr;

    log->info("indexing thread done...");
  } // operator()
}; // struct index_loop


auto main(int argc, char* argv[]) -> int {
  Logger::init();
  auto log = spdlog::stdout_color_mt("batch-fm-index");

  std::string rname;
  int lcp_min = 0;

  try {
    cxxopts::Options options(argv[0]);

    options.add_options()("r,reference", "directory with reference sequences", cxxopts::value<std::string>(rname))
      ("l,lcp", "report matches with lcp greater or equal", cxxopts::value<int>(lcp_min)->default_value("0"));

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

  std::jthread ti(index_loop{rname});
  std::jthread tq(query_loop{lcp_min});

  return 0;
}
