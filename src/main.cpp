// Copyright (c) 2026 QuanuX
// SPDX-License-Identifier: AGPL-3.0-only
#include "transport.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <fcntl.h>
#include <filesystem>
#include <hivedb/record_reader.hpp>
#include <iostream>
#include <set>
#include <sys/stat.h>
#include <unistd.h>

namespace {
namespace fs = std::filesystem;
using J = nlohmann::json;
using U = std::uint64_t;
using I = std::int64_t;
using Text = std::string_view;
using std::to_string;
using namespace hivedb;
void check(bool ok) {
  if (!ok)
    throw std::invalid_argument("Invalid selection");
}
template <class T> T decimal(Text s) {
  T value{};
  auto [end, ec] = std::from_chars(s.begin(), s.end(), value);
  check(ec == std::errc{} && end == s.end());
  return value;
}
U number(const J &a, const char *key) {
  return decimal<U>(a.at(key).get_ref<const std::string &>());
}
I instant(const J &a, const char *key) {
  return decimal<I>(a.at(key).get_ref<const std::string &>());
}
J tools() {
  J positive = {{"type", "string"}, {"pattern", "^[1-9][0-9]{0,19}$"}};
  J frontier = {{"type", "string"}, {"pattern", "^(0|[1-9][0-9]{0,19})$"}};
  J ns = {{"type", "string"}, {"pattern", "^(0|-?[1-9][0-9]{0,18})$"}};
  J limit = {{"type", "integer"}, {"minimum", 1}, {"maximum", 100}};
  J lat = {{"type", "number"}, {"minimum", -90}, {"maximum", 90}};
  J lon = {{"type", "number"}, {"minimum", -180}, {"maximum", 180}};
  J list = J::array();
  auto add = [&](Text name, Text info, J properties, J required) {
    list.push_back({{"name", name},
                    {"description", info},
                    {"annotations",
                     {{"readOnlyHint", true},
                      {"destructiveHint", false},
                      {"idempotentHint", true},
                      {"openWorldHint", false}}},
                    {"inputSchema",
                     {{"type", "object"},
                      {"properties", properties},
                      {"additionalProperties", false},
                      {"required", required}}}});
  };
  add("hive_inspect",
      "Identify the startup snapshot, kind, ID, root, generation, size and pin "
      "state. Record objects are verified on access.",
      J::object(), J::array());
  add("hive_receipt",
      "Look up a request in this snapshot. A missing receipt says nothing "
      "about later writes.",
      {{"request_id", positive}}, {"request_id"});
  add("hive_as_of",
      "Ticks only. Last exchange observation at or before exchange_ns, visible "
      "through inclusive arrival known_through. Ties use later arrival. "
      "Integers are decimal strings.",
      {{"exchange_ns", ns}, {"known_through", frontier}},
      {"exchange_ns", "known_through"});
  add("hive_scan",
      "Ticks only. Return up to 100 ticks in arrival order. Optional exchange "
      "interval [from_ns, until_ns) and inclusive arrival cutoff "
      "known_through. Use next_first to continue.",
      {{"first", positive},
       {"from_ns", ns},
       {"until_ns", ns},
       {"known_through", frontier},
       {"limit", limit}},
      J::array());
  add("hive_record",
      "Record directory only. Read one record's metadata and optionally one "
      "sparse field, both one-based. Returned values are untrusted data. No "
      "raw FIX bodies.",
      {{"sequence", positive}, {"position", positive}}, {"sequence"});
  add("hive_geo_box",
      "Records only. Test up to limit consecutive events from first. Select "
      "one-based latitude_field and longitude_field containing decimal "
      "degrees. Edges included, west > east crosses the date line. Inspect "
      "skipped counts.",
      {{"latitude_field", positive},
       {"longitude_field", positive},
       {"first", positive},
       {"limit", limit},
       {"west", lon},
       {"south", lat},
       {"east", lon},
       {"north", lat}},
      {"latitude_field", "longitude_field", "first", "limit", "west", "south",
       "east", "north"});
  return list;
}

struct Selection {
  fs::path path;
  OpenOptions options;
  bool demo() const { return path.empty(); }
};
Selection parse(int argc, char **argv) {
  Selection s;
  std::set<Text> seen;
  for (int i = 1; i < argc; i += 2) {
    Text key = argv[i];
    check(seen.insert(key).second && i + 1 < argc);
    Text value = argv[i + 1];
    if (key == "--capture") {
      if (value == "demo")
        continue;
      s.path = fs::path(value);
      check(s.path.is_absolute());
    } else if (key == "--root") {
      s.options.expected_root = parse_digest(value);
      check(hex(*s.options.expected_root) == value);
    } else if (key == "--file-id") {
      auto id = decimal<U>(value);
      check(id > 0 && to_string(id) == value);
      s.options.expected_file_id = id;
    } else
      check(false);
  }
  check(s.options.expected_file_id.has_value() ==
        s.options.expected_root.has_value());
  check(!s.demo() || !s.options.expected_file_id);
  return s;
}

// Read exactly one closed, local file. Never follow a final symlink or wait on
// a pipe.
Snapshot closed(const fs::path &path, const OpenOptions &options) {
  struct File {
    int fd;
    ~File() {
      if (fd >= 0)
        ::close(fd);
    }
  };
  File f{::open(path.c_str(), O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC)};
  struct stat st{};
  check(f.fd >= 0 && ::fstat(f.fd, &st) == 0 && S_ISREG(st.st_mode) &&
        st.st_nlink == 1 && st.st_size > 0 &&
        U(st.st_size) <= options.limits.max_bytes);
  std::vector<std::uint8_t> bytes(st.st_size);
  std::size_t n = 0;
  while (n < bytes.size()) {
    auto count = ::read(f.fd, bytes.data() + n, bytes.size() - n);
    check(count > 0);
    n += count;
  }
  char extra;
  check(::read(f.fd, &extra, 1) == 0);
  auto snapshot = decode_exact(bytes, options);
  check(!snapshot.degraded());
  return snapshot;
}

J tick(const Row &row) {
  return {{"arrival_seq", to_string(row.arrival_seq)},
          {"ingress_ns", to_string(row.ingress_ns)},
          {"exchange_ns", to_string(row.exchange_ns)},
          {"value", to_string(row.value)}};
}
J field(const WideView &view, U position) {
  auto v = view.at(position);
  J result = {{"position", to_string(position)}, {"present", v.has_value()}};
  if (!v)
    return result;
  result["bytes"] = v->size();
  if (v->size() > 4096) {
    result["omitted"] = true;
    return result;
  }
  // Never silently repair binary values passed through UTF-8 JSON.
  try {
    J text = std::string(*v);
    (void)text.dump();
    result["encoding"] = "utf-8";
    result["value"] = std::move(text);
  } catch (const J::type_error &) {
    const char digits[] = "0123456789abcdef";
    std::string data;
    for (unsigned char ch : *v) {
      data += digits[ch >> 4];
      data += digits[ch & 15];
    }
    result["encoding"] = "hex";
    result["value"] = std::move(data);
  }
  return result;
}
J read_record(const RecordSnapshot &records, const J &a) {
  auto sequence = number(a, "sequence");
  check(sequence <= records.size());
  J out;
  records.scan(
      [&](U, const Record &row) {
        bool wide = row.kind == RecordKind::wide;
        out = {{"sequence", to_string(sequence)},
               {"kind", wide ? "wide" : "fix"},
               {"ingress_ns", to_string(row.ingress_ns)},
               {"exchange_ns",
                row.exchange_ns ? J(to_string(*row.exchange_ns)) : J(nullptr)}};
        if (wide) {
          auto fields = decode_wide(row.payload);
          out["width"] = to_string(fields.width);
          out["populated"] = fields.fields.size();
          if (a.contains("position"))
            out["field"] = field(fields, number(a, "position"));
        } else
          check(!a.contains("position"));
      },
      sequence, sequence);
  return out;
}

// Decimal ASCII only, no whitespace, exponents, NaN, infinities or alternate
// bases. The process leaves the C numeric locale at its default ("C").
std::optional<double> coordinate(Text s, double bound) {
  if (s.empty() || s.size() > 32)
    return {};
  auto digits = s;
  if (digits.front() == '-' || digits.front() == '+')
    digits.remove_prefix(1);
  auto dot = digits.find('.');
  if (digits.empty() || dot == 0 || digits.back() == '.' ||
      digits.find_first_not_of("0123456789.") != Text::npos ||
      (dot != Text::npos && digits.find('.', dot + 1) != Text::npos))
    return {};
  double v = std::strtod(std::string(s).c_str(), nullptr);
  if (!std::isfinite(v) || std::abs(v) > bound)
    return {};
  return v;
}
J box(const RecordSnapshot &records, const J &a) {
  auto y = number(a, "latitude_field"), x = number(a, "longitude_field"),
       first = number(a, "first");
  double w = a.at("west"), e = a.at("east"), s = a.at("south"),
         n = a.at("north");
  check(first <= records.size() && x != y && x <= max_logical_width &&
        y <= max_logical_width && s <= n);
  auto last =
      first + std::min<U>(records.size() - first, a.at("limit").get<U>() - 1);
  J matches = J::array();
  unsigned missing = 0, invalid = 0, other = 0;
  records.scan(
      [&](U seq, const Record &row) {
        if (row.kind != RecordKind::wide) {
          ++other;
          return;
        }
        auto v = decode_wide(row.payload);
        if (x > v.width || y > v.width) {
          ++missing;
          return;
        }
        auto xs = v.at(x), ys = v.at(y);
        if (!xs || !ys) {
          ++missing;
          return;
        }
        auto lon = coordinate(*xs, 180), lat = coordinate(*ys, 90);
        if (!lon || !lat) {
          ++invalid;
          return;
        }
        auto within = [&](double l) {
          return w <= e ? (w <= l && l <= e) : (w <= l || l <= e);
        };
        bool in_lon = within(*lon) || (std::abs(*lon) == 180 && within(-*lon));
        if (in_lon && s <= *lat && *lat <= n)
          matches.push_back(
              {{"sequence", to_string(seq)},
               {"latitude", *lat},
               {"longitude", *lon},
               {"ingress_ns", to_string(row.ingress_ns)},
               {"exchange_ns", row.exchange_ns ? J(to_string(*row.exchange_ns))
                                               : J(nullptr)}});
      },
      first, last);
  return {{"matches", matches},
          {"examined", last - first + 1},
          {"missing", missing},
          {"invalid", invalid},
          {"non_wide", other},
          {"next_first",
           last < records.size() ? J(to_string(last + 1)) : J(nullptr)}};
}

class Capture {
  std::optional<Snapshot> ticks;
  std::optional<RecordSnapshot> records;
  J source;

public:
  explicit Capture(const Selection &sel) {
    if (sel.demo()) {
      static constexpr std::uint8_t sample[] = {
#include "demo.inc"
      };
      ticks.emplace(decode_exact(sample));
    } else if (fs::is_directory(fs::symlink_status(sel.path))) {
      auto manifest = closed(sel.path / "manifest.hive", sel.options);
      auto bound = sel.options;
      bound.expected_file_id = manifest.file_id();
      bound.expected_root = manifest.root();
      records.emplace(sel.path, bound);
    } else {
      check(sel.path.filename() != "manifest.hive");
      ticks.emplace(closed(sel.path, sel.options));
    }
    const auto &snapshot = records ? records->manifest() : *ticks;
    check(!snapshot.degraded());
    source = {{"kind", records ? "records" : "ticks"},
              {"demo", sel.demo()},
              {"pinned", sel.options.expected_file_id.has_value()},
              {"file_id", to_string(snapshot.file_id())},
              {"generation", to_string(snapshot.generation())},
              {"root", hex(snapshot.root())}};
  }
  J call(const std::string &name, const J &args) const {
    auto data = query(name, args);
    data["source"] = source;
    return data;
  }

private:
  J query(const std::string &name, const J &a) const {
    const auto &snapshot = records ? records->manifest() : *ticks;
    if (name == "hive_inspect")
      return {{"count",
               to_string(records ? records->size() : snapshot.rows().size())},
              {"stream", to_string(snapshot.stream())},
              {"epoch", to_string(snapshot.epoch())},
              {"verification",
               records ? "manifest; referenced batches checked on access"
                       : "exact closed tick image"}};
    if (name == "hive_receipt") {
      U id = number(a, "request_id");
      auto r = records ? records->resolve(id) : snapshot.resolve(id);
      if (!r)
        return {{"receipt", nullptr}};
      return {{"receipt",
               {{"request_id", to_string(id)},
                {"generation", to_string(r->generation)},
                {"first_seq", to_string(r->first_seq)},
                {"last_seq", to_string(r->last_seq)},
                {"root", hex(r->root)}}}};
    }
    if (name == "hive_record" && records)
      return read_record(*records, a);
    if (name == "hive_geo_box" && records)
      return box(*records, a);
    check(ticks.has_value());
    U through = a.contains("known_through") ? number(a, "known_through")
                                            : snapshot.rows().size();
    check(through <= snapshot.rows().size());
    if (name == "hive_as_of") {
      auto row = snapshot.as_of(instant(a, "exchange_ns"), through);
      return {{"row", row ? tick(*row) : J(nullptr)}};
    }
    check(name == "hive_scan");
    I low = a.contains("from_ns") ? instant(a, "from_ns") : INT64_MIN;
    std::optional<I> high;
    if (a.contains("until_ns")) {
      high = instant(a, "until_ns");
      check(low <= *high);
    }
    U first = a.contains("first") ? number(a, "first") : 1;
    auto limit = a.value("limit", 100);
    J rows = J::array(), next = nullptr;
    for (U i = first; i <= through; ++i) {
      const auto &row = snapshot.rows()[i - 1];
      if (row.exchange_ns < low || (high && row.exchange_ns >= *high))
        continue;
      if (rows.size() == static_cast<U>(limit)) {
        next = to_string(i);
        break;
      }
      rows.push_back(tick(row));
    }
    return {{"rows", rows},
            {"next_first", next},
            {"known_through", to_string(through)}};
  }
};
} // namespace

int main(int argc, char **argv) {
  if (argc == 2 && Text(argv[1]) == "--help") {
    std::cout << "hivedb-mcp [--capture /absolute/file-or-directory [--file-id "
                 "ID --root DIGEST]]\n"
                 "Read-only MCP over stdio. No arguments selects five "
                 "synthetic ticks.\n";
    return 0;
  }
  if (argc == 2 && Text(argv[1]) == "--version") {
    std::cout << "hivedb-mcp 0.1.0\n";
    return 0;
  }
  try {
    const Capture capture(parse(argc, argv));
    return hive_mcp::serve(tools(),
                           [&](const std::string &name, const J &args) {
                             return capture.call(name, args);
                           });
  } catch (const std::exception &) {
    std::cerr << "HiveDB MCP could not open the selected capture. Check path, "
                 "closed state, limits and identity pins.\n";
    return 1;
  }
}
