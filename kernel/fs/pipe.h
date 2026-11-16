#pragma once

#include "arch/machine.h"
#include "sched/atomic.h"
#include "sched/mutex.h"
#include <cstdint>

// A pipe's bytes, oldest first, in data
struct Buffer {
  static constexpr uint64_t CAPACITY = 4096; // at least 256

  char *data = nullptr;
  uint64_t count = 0;

  uint64_t space() const { return CAPACITY - count; }

  // Adds n bytes at the end (n <= space()
  void put(const char *src, uint64_t n) {
    memcpy(data + count, src, n);
    count += n;
  }

  // Removes the n oldest bytes (n <= count), moving the rest to the front
  void drop(uint64_t n) {
    for (uint64_t i = n; i < count; i++) {
      data[i - n] = data[i];
    }
    count -= n;
  }
};

// Shared by both ends of a pipe
struct Pipe {
  Mutex<Buffer> buffer{};
  Atomic<bool> writer_alive{true};
  Atomic<bool> reader_alive{true};

  Pipe() { buffer.unshared().data = new char[Buffer::CAPACITY]; }
  ~Pipe() { delete[] buffer.unshared().data; }

  Pipe(const Pipe &) = delete;
  Pipe &operator=(const Pipe &) = delete;
};
