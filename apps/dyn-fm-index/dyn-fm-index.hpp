#ifndef DYN_FM_INDEX_HPP
#define DYN_FM_INDEX_HPP

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <format>
#include <map>
#include <string>
#include <vector>

#include <framework/ShardRequirements.h>

#include <sdsl/suffix_arrays.hpp>
#include <sdsl/suffix_array_algorithm.hpp>


using record_type = std::pair<std::string, std::string>;
using offset_type = uint_fast64_t;


template <de::RecordInterface R>
class fm_index_shard {
public:
  static inline std::string NAME = "noname";
  static inline int SUFFIX_LIMIT = 2;

  using RECORD = R;

  explicit fm_index_shard(de::BufferView<R>&& buffer) : name_{m_get_name__()} {
    // 1. concatenate texts from the buffer
    std::string T;

    // we are assuming here that records have been sanitized earlier
    // (i.e., check for the text length and alphabet, etc.)
    text_off_ = g_text_len_;
    record_count_ = 0;

    for (int i = 0, end = buffer.get_record_count(); i < end; ++i) {
      auto* r = buffer.get(i);

      if (!r->is_deleted()) {
        offset2rec_[g_text_len_] = r->rec.first;
        T += r->rec.second;
        g_text_len_ += r->rec.second.size();
      }
    } // for i

    // 2. build index
    sdsl::construct_im(fm_index_, T.c_str(), 1);
  } // fm_index_shard


  explicit fm_index_shard(const std::vector<const fm_index_shard*>& shards) : name_{m_get_name__()} {
    // 1. concatenate texts
    text_off_ = shards[0]->text_off_;

    std::string T;

    for (auto s : shards) {
      auto t = sdsl::extract(s->fm_index_, 0, s->fm_index_.size() - 2);
      T += t;
    }

    // 2. build index
    sdsl::construct_im(fm_index_, T.c_str(), 1);
  } // fm_index_shard


  static inline offset_type length() { return g_text_len_; }


  // FM-index returns longest common suffix :-)
  template <typename OutputIterator>
  bool lcs(const std::string& s, OutputIterator out, int threshold = SUFFIX_LIMIT) const {
    std::vector<offset_type> res;

    std::size_t l = fm_index_search(fm_index_, s, std::back_inserter(res), threshold);
    if (res.empty()) return false;

    for (auto pos : res) {
      auto iter = offset2rec_.upper_bound(text_off_ + pos);
      if (iter != offset2rec_.end()) {
        auto r = std::make_pair((--iter)->second, l);
        *(out++) = std::move(r);
      }
    }

    return true;
  } // lcs


  de::Wrapped<R>* point_lookup(const R&, bool) { return nullptr; }

  std::size_t get_record_count() const { return record_count_; }

  std::size_t get_tombstone_count() const { return 0; }

  std::size_t get_memory_usage() const { return 0; }

  std::size_t get_aux_memory_usage() const { return 0; }


private:
  static inline std::atomic_int scount_ = 0; // shard counter
  static inline offset_type g_text_len_ = 0; // total lenght of the texts to index
  static inline std::map<offset_type, std::string> offset2rec_;

  std::string name_;
  std::size_t record_count_{0};

  offset_type text_off_{0};

  sdsl::csa_wt<> fm_index_;


  static std::string m_get_name__() {
    auto c = scount_.fetch_add(1);
    return NAME + std::format("{:08}", c);
  } // m_get_name__

}; // class fm_index_shard


template <de::ShardInterface S>
class fm_index_exact_match_interface {
public:
  const static bool EARLY_ABORT = false;
  const static bool SKIP_DELETE_FILTER = true;

  using R = typename S::RECORD;

  // result is: (string_id, query_lcp)
  using ResultBase = std::pair<std::string, offset_type>;

  using ResultType = std::vector<ResultBase>;
  using LocalResultType = std::vector<ResultBase>;

  using Parameters = std::string;
  using LocalQuery = Parameters*;

  struct LocalQueryBuffer {
    de::BufferView<R>* buffer;
    LocalQuery param;
  };

  struct BufferState {
    de::BufferView<R>* buffer;
  };

  static LocalQuery* local_preproc(S* shard, Parameters* param) {
    return new LocalQuery{param};
  }

  static LocalQueryBuffer* local_preproc_buffer(de::BufferView<R>* buffer, Parameters* param) {
    return new LocalQueryBuffer{buffer, param};
  }

  static void distribute_query(Parameters*, const std::vector<LocalQuery*>&, LocalQueryBuffer*) { }


  static LocalResultType local_query(S* shard, LocalQuery* param) {
    LocalResultType out;
    const std::string& q = **param;

    bool res = shard->lcs(q, std::back_inserter(out));

    return out;
  }


  static LocalResultType local_query_buffer(LocalQueryBuffer* param) {
    LocalResultType out;

    de::BufferView<R>* buffer = param->buffer;
    const std::string& q = *(param->param);

    if (q.size() < S::SUFFIX_LIMIT) return out;

    auto searcher = std::boyer_moore_horspool_searcher(q.rbegin(), q.rbegin() + S::SUFFIX_LIMIT);
    int best_lcs = 0;

    for (int i = 0, end = buffer->get_record_count(); i < end; ++i) {
      auto* r = buffer->get(i);

      if (!r->is_deleted()) {
        auto iter = r->rec.second.rbegin();
        auto last = r->rec.second.rend();

        best_lcs = 0;

        // search seeds, then extend
        while (iter != last) {
          iter = std::search(iter, last, searcher);

          if (iter != last) {
            // we have a seed, let's try to get lcp
            int lcs = S::SUFFIX_LIMIT;

            while ((iter + lcs < last) && (q.rbegin() + lcs < q.rend()) && (*(iter + lcs) == *(q.rbegin() + lcs))) {
              lcs++;
            }

            best_lcs = std::max(best_lcs, lcs);
            iter++;
          }
        } // while (iter != last)

        if (best_lcs > 0) {
          out.push_back(ResultBase{r->rec.first, best_lcs});
        }
      } // if !r->is_deleted
    } // for i

    return out;
  }


  static void combine(std::vector<LocalResultType>& results, Parameters* param, ResultType& output) {
    output.clear();

    auto cmp = [](const ResultBase& l, const ResultBase& r) { return l.second > r.second; };

    for (auto& v : results) {
      if (!v.empty()) {
        std::sort(v.begin(), v.end(), cmp);

        auto k = *v.begin();

        // we directly compare LCP
        if (output.empty() || (output[0].second <= k.second)) {
          auto r = std::equal_range(v.begin(), v.end(), k, cmp);
          std::move(r.first, r.second, std::back_inserter(output));
        }
      }
    }

    if (!output.empty()) {
      std::sort(output.begin(), output.end(), cmp);

      auto k = *output.begin();
      auto r = std::equal_range(output.begin(), output.end(), k, cmp);

      output.erase(r.second, output.end());
    }
  } // combine


  static bool repeat(Parameters*, ResultType&, const std::vector<LocalQuery*>&, LocalQueryBuffer*) {
    return false;
  } // repeat

}; // fm_index_exact_match_interface

#endif // DYN_FM_INDEX_HPP
