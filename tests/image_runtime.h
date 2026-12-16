// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <HolonightFileBrowser/preview/runtime_options.h>
#include <cstring>
#include <span>
namespace files_test {
inline HolonightFileBrowser::ImageRuntimeOptions imageRuntime = HolonightFileBrowser::defaultImageRuntimeOptions();
inline void readImageRuntime(int& argc, char** argv) {
  const auto count = static_cast<std::size_t>(argc);
  auto arguments = std::span(argv, count + 1);
  for (std::size_t i = 1; i + 1 < count; ++i) {
    if (std::strcmp(arguments[i], "--image-runtime") == 0) {
      imageRuntime.directory = QString::fromLocal8Bit(arguments[i + 1]);
      for (std::size_t j = i; j + 2 <= count; ++j) {
        arguments[j] = arguments[j + 2];
      }
      argc -= 2;
      break;
    }
  }
}
}  // namespace files_test
