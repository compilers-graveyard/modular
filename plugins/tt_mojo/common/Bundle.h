#pragma once

#include <string>
#include <string_view>

namespace Tensix {

// TT1 (unary), TT2 (binary) and TTM (matmul) store count width and output
// index, then four NUL-terminated strings. No filesystem paths or host
// pointers.
struct Bundle {
  unsigned boundBytes = 0;
  unsigned output = 0;
  unsigned inputs = 2;
  bool matmul = false;
  std::string name, reader, compute, writer;
};

inline std::string encode(const Bundle &bundle) {
  std::string data =
      bundle.matmul ? "TTM" : (bundle.inputs == 1 ? "TT1" : "TT2");
  data += char('0' + bundle.boundBytes);
  data += char('0' + bundle.output);
  for (auto *field :
       {&bundle.name, &bundle.reader, &bundle.compute, &bundle.writer}) {
    data += *field;
    data += '\0';
  }
  return data;
}

inline bool decode(std::string_view data, Bundle &bundle) {
  if (data.size() < 5 ||
      (!data.starts_with("TT1") && !data.starts_with("TT2") &&
       !data.starts_with("TTM")) ||
      (data[3] != '4' && data[3] != '8') || data[4] < '0' || data[4] > '2')
    return false;
  bundle.matmul = data.starts_with("TTM");
  bundle.boundBytes = data[3] - '0';
  bundle.output = data[4] - '0';
  bundle.inputs = data.starts_with("TT1") ? 1 : 2;
  if (bundle.output > bundle.inputs)
    return false;
  data.remove_prefix(5);
  for (auto *field :
       {&bundle.name, &bundle.reader, &bundle.compute, &bundle.writer}) {
    auto end = data.find('\0');
    if (!end || end == std::string_view::npos)
      return false;
    *field = data.substr(0, end);
    data.remove_prefix(end + 1);
  }
  return data.empty();
}
} // namespace Tensix
