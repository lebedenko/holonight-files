// SPDX-License-Identifier: GPL-3.0-or-later
// Standalone comparison for the Linux join primitive used by Qt 6.12.1.
#include <cstdio>
#include <pthread.h>
#include <time.h>

int main(int argc, char**) {
  pthread_t thread{};
  if (pthread_create(&thread, nullptr, [](void*) -> void* { return nullptr; }, nullptr) != 0) {
    return 1;
  }
  timespec deadline{};
  if (clock_gettime(CLOCK_MONOTONIC, &deadline) != 0) {
    return 2;
  }
  deadline.tv_sec += 5;
  const int result =
      argc == 1 ? pthread_join(thread, nullptr) : pthread_clockjoin_np(thread, nullptr, CLOCK_MONOTONIC, &deadline);
  std::fprintf(stderr, "join returned %d\n", result);
  return result;
}
