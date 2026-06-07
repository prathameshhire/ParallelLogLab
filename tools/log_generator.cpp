#include <array>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <random>
#include <stdexcept>
#include <string>

namespace {

struct Options {
  std::uint64_t lines{1000};
  std::uint64_t seed{42};
  std::string output_path;
  bool help{false};
};

struct WeightedText {
  const char* value;
  int weight;
};

struct WeightedStatus {
  int value;
  int weight;
};

struct DateTime {
  int year{2026};
  int month{6};
  int day{6};
  int hour{0};
  int minute{0};
  int second{0};
};

constexpr std::array<WeightedText, 4> kMethods = {{
    {"GET", 65},
    {"POST", 20},
    {"PUT", 10},
    {"DELETE", 5},
}};

constexpr std::array<WeightedText, 10> kPaths = {{
    {"/api/users", 18},
    {"/api/orders", 15},
    {"/api/products", 14},
    {"/api/cart", 10},
    {"/api/search", 12},
    {"/api/auth/login", 8},
    {"/api/auth/logout", 5},
    {"/health", 8},
    {"/metrics", 4},
    {"/static/app.js", 6},
}};

constexpr std::array<WeightedStatus, 12> kStatuses = {{
    {200, 70},
    {201, 6},
    {204, 5},
    {301, 3},
    {400, 3},
    {401, 2},
    {403, 1},
    {404, 4},
    {429, 1},
    {500, 2},
    {502, 1},
    {503, 2},
}};

void print_usage(std::ostream& output) {
  output << "Usage: pll_log_generator [--lines <count>] [--seed <value>] [--output <path>]\n";
  output << "\n";
  output << "Examples:\n";
  output << "  pll_log_generator --lines 100000 --output sample.log --seed 42\n";
  output << "  pll_log_generator --lines 100000 --seed 42 > sample.log\n";
  output << "\n";
  output << "Options:\n";
  output << "  --help, -h           Print this help text.\n";
  output << "  --lines <count>      Number of log lines to generate. Default: 1000.\n";
  output << "  --seed <value>       Deterministic random seed. Default: 42.\n";
  output << "  --output <path>      Write logs to a file instead of stdout.\n";
}

std::uint64_t parse_u64(const std::string& value, const std::string& option_name) {
  if (value.empty() || value.front() == '-') {
    throw std::runtime_error(option_name + " must be a non-negative integer");
  }

  std::size_t parsed_chars = 0;
  std::uint64_t parsed = 0;
  try {
    parsed = std::stoull(value, &parsed_chars, 10);
  } catch (const std::exception&) {
    throw std::runtime_error(option_name + " must be a non-negative integer");
  }

  if (parsed_chars != value.size()) {
    throw std::runtime_error(option_name + " must be a non-negative integer");
  }
  return parsed;
}

std::string read_option_value(int& index, int argc, char** argv, const std::string& option_name) {
  if (index + 1 >= argc) {
    throw std::runtime_error("missing value for " + option_name);
  }
  ++index;
  return argv[index];
}

Options parse_options(int argc, char** argv) {
  Options options;

  for (int index = 1; index < argc; ++index) {
    const std::string arg = argv[index];
    if (arg == "--help" || arg == "-h") {
      options.help = true;
      return options;
    }
    if (arg == "--lines") {
      options.lines = parse_u64(read_option_value(index, argc, argv, arg), arg);
      continue;
    }
    if (arg == "--seed") {
      options.seed = parse_u64(read_option_value(index, argc, argv, arg), arg);
      continue;
    }
    if (arg == "--output") {
      options.output_path = read_option_value(index, argc, argv, arg);
      if (options.output_path.empty()) {
        throw std::runtime_error("--output must not be empty");
      }
      continue;
    }

    throw std::runtime_error("unknown argument: " + arg);
  }

  return options;
}

bool is_leap_year(int year) {
  return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
}

int days_in_month(int year, int month) {
  constexpr std::array<int, 12> kDays = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  if (month == 2 && is_leap_year(year)) {
    return 29;
  }
  return kDays[static_cast<std::size_t>(month - 1)];
}

DateTime make_timestamp(std::uint64_t seconds_from_start) {
  DateTime timestamp;
  std::uint64_t days = seconds_from_start / 86400;
  const std::uint64_t seconds_of_day = seconds_from_start % 86400;

  timestamp.hour = static_cast<int>(seconds_of_day / 3600);
  timestamp.minute = static_cast<int>((seconds_of_day % 3600) / 60);
  timestamp.second = static_cast<int>(seconds_of_day % 60);

  while (days > 0) {
    const int remaining_days_in_month =
        days_in_month(timestamp.year, timestamp.month) - timestamp.day + 1;
    if (days < static_cast<std::uint64_t>(remaining_days_in_month)) {
      timestamp.day += static_cast<int>(days);
      break;
    }

    days -= static_cast<std::uint64_t>(remaining_days_in_month);
    timestamp.day = 1;
    ++timestamp.month;
    if (timestamp.month > 12) {
      timestamp.month = 1;
      ++timestamp.year;
    }
  }

  return timestamp;
}

void write_timestamp(std::ostream& output, const DateTime& timestamp) {
  const char old_fill = output.fill('0');
  output << std::setw(4) << timestamp.year << "-" << std::setw(2) << timestamp.month << "-"
         << std::setw(2) << timestamp.day << "T" << std::setw(2) << timestamp.hour << ":"
         << std::setw(2) << timestamp.minute << ":" << std::setw(2) << timestamp.second << "Z";
  output.fill(old_fill);
}

template <typename WeightedArray>
auto choose_weighted(const WeightedArray& choices, std::mt19937_64& rng) -> decltype(choices[0].value) {
  int total_weight = 0;
  for (const auto& choice : choices) {
    total_weight += choice.weight;
  }

  std::uniform_int_distribution<int> distribution(1, total_weight);
  int selected = distribution(rng);
  for (const auto& choice : choices) {
    selected -= choice.weight;
    if (selected <= 0) {
      return choice.value;
    }
  }

  return choices.back().value;
}

std::string make_ip(std::mt19937_64& rng) {
  std::uniform_int_distribution<int> octet(0, 255);
  std::uniform_int_distribution<int> host(1, 254);
  return "10." + std::to_string(octet(rng)) + "." + std::to_string(octet(rng)) + "." +
         std::to_string(host(rng));
}

int make_latency(std::mt19937_64& rng) {
  std::uniform_int_distribution<int> bucket(1, 100);
  const int selected_bucket = bucket(rng);
  if (selected_bucket <= 88) {
    std::uniform_int_distribution<int> low_latency(5, 120);
    return low_latency(rng);
  }
  if (selected_bucket <= 98) {
    std::uniform_int_distribution<int> elevated_latency(121, 800);
    return elevated_latency(rng);
  }

  std::uniform_int_distribution<int> outlier_latency(801, 3000);
  return outlier_latency(rng);
}

void write_log_line(std::ostream& output, std::mt19937_64& rng, std::uint64_t index) {
  const std::uint64_t seconds_from_start = index + (index / 30);
  write_timestamp(output, make_timestamp(seconds_from_start));
  output << " " << make_ip(rng);
  output << " " << choose_weighted(kMethods, rng);
  output << " " << choose_weighted(kPaths, rng);
  output << " " << choose_weighted(kStatuses, rng);
  output << " " << make_latency(rng) << "\n";
}

int run_generator(const Options& options) {
  std::ofstream file_output;
  std::ostream* output = &std::cout;

  if (!options.output_path.empty()) {
    file_output.open(options.output_path, std::ios::binary);
    if (!file_output) {
      std::cerr << "error: failed to open output file: " << options.output_path << "\n";
      return 1;
    }
    output = &file_output;
  }

  std::mt19937_64 rng(options.seed);
  for (std::uint64_t index = 0; index < options.lines; ++index) {
    write_log_line(*output, rng, index);
  }

  if (!*output) {
    std::cerr << "error: failed while writing generated logs\n";
    return 1;
  }
  return 0;
}

}  // namespace

int main(int argc, char** argv) {
  try {
    const Options options = parse_options(argc, argv);
    if (options.help) {
      print_usage(std::cout);
      return 0;
    }
    return run_generator(options);
  } catch (const std::exception& error) {
    std::cerr << "error: " << error.what() << "\n\n";
    print_usage(std::cerr);
    return 1;
  }
}
