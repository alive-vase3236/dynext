#ifndef COMMON_HPP
#define COMMON_HPP

#include <iterator>
#include <limits>
#include <string>

#include <sdsl/suffix_arrays.hpp>
#include <sdsl/suffix_array_algorithm.hpp>


using length_type = uint32_t;
inline constexpr auto SUFFIX_LEN_LIMIT = std::numeric_limits<length_type>::max() - 1;

template <typename Iter, typename Comp>
Iter range(Iter first, Iter last, Comp comp) {
  if (first == last) {
    return last;
  }
  Iter iter = first;
  for (; (iter != last) && comp(*first, *iter); ++iter);
  return iter;
}

template <typename Iter>
inline Iter range(Iter first, Iter last) {
  using value_type = typename std::iterator_traits<Iter>::value_type;
  return range(first, last, std::equal_to<value_type>());
}

inline std::string normalize_string(std::string s, int size = 1) {
  std::string T;

  // normalize sequence
  std::transform(s.begin(), s.end(), s.begin(), [](char c) { return std::toupper(c); });

  // do segmentation into valid substrings
  auto first = s.begin();
  auto last = s.end();

  while (first != last) {
    auto temp =
      std::find_if(first, last, [](char c) { return ((c != 'A') && (c != 'C') && (c != 'G') && (c != 'T')); });

    // we add only sufficiently long valid substrings
    // we also enforce that suffixes longer than SUFFIX_LEN_LIMIT
    // are broken into pieces (with potential loss of information at the end of fragment)
    for (; first < temp; first += SUFFIX_LEN_LIMIT) {
      auto end = std::min(temp, first + SUFFIX_LEN_LIMIT);
      if ((end - first) >= size) {
        T.append(first, end);
        T += "$";
      }
    }

    // Ns tend to form long segments
    first = range(temp, last);
  } // while first

  return T;
}

template <typename Index, typename OutputIterator>
inline std::size_t fm_index_search(const Index& index, const std::string& s, OutputIterator out, int threshold) {
  size_t l = 0, r = index.size() - 1;
  size_t l_res, r_res;
  int suffix_length = 0;

  // iterate over the pattern from end to beginning
  for (auto it = s.rbegin(); it != s.rend(); ++it) {
    char c = *it;
    // use built-in backward_search for a single character
    size_t occ_count = sdsl::backward_search(index, l, r, c, l_res, r_res);
    if (occ_count > 0) {
      suffix_length++;
      l = l_res;
      r = r_res;
    } else {
      break;
    }
  }

  // if a matching suffix was found, fill the output buffer with the positions
  if (suffix_length != 0 && suffix_length > threshold) {
    for (size_t i = l; i <= r; i++) {
      *(out++) = index[i];
    }
  }

  // return the length of the longest matching suffix
  return suffix_length;
}

#endif // COMMON_HPP
