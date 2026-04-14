#ifndef LOGGER_HPP
#define LOGGER_HPP

#include <spdlog/spdlog.h>
#include <spdlog/cfg/env.h>
#include <spdlog/sinks/stdout_color_sinks.h>

struct Logger {
  static void init() { spdlog::set_pattern("%Y-%m-%d %H:%M:%S [%^%l%$] %n: %v"); }
}; // struct Logger

#endif // LOGGER_HPP
