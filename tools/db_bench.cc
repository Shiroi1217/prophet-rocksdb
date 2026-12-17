//  Copyright (c) 2013-present, Facebook, Inc.  All rights reserved.
//  This source code is licensed under both the GPLv2 (found in the
//  COPYING file in the root directory) and Apache 2.0 License
//  (found in the LICENSE.Apache file in the root directory).
//
// Copyright (c) 2011 The LevelDB Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file. See the AUTHORS file for names of contributors.

#ifndef GFLAGS
#include <cstdio>
int main() {
  fprintf(stderr, "Please install gflags to run rocksdb tools\n");
  return 1;
}
#else
#include <fcntl.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <string>
#include <thread>

#include "rocksdb/db_bench_tool.h"

namespace {

// 把 stdout/stderr 同时写到终端和日志文件（相当于内置 tee）。
// 日志路径取环境变量 DB_BENCH_LOG_FILE，缺省为当前目录下
// db_bench_YYYYmmdd_HHMMSS.log。
int tee_saved_out = -1;
int tee_saved_err = -1;
std::thread tee_thread;
bool tee_running = false;

void WriteAll(int fd, const char* buf, ssize_t n) {
  while (n > 0) {
    ssize_t w = write(fd, buf, n);
    if (w <= 0) return;
    buf += w;
    n -= w;
  }
}

void StopOutputTee() {
  if (!tee_running) return;
  tee_running = false;
  fflush(stdout);
  fflush(stderr);
  dup2(tee_saved_out, STDOUT_FILENO);
  dup2(tee_saved_err, STDERR_FILENO);
  if (tee_thread.joinable()) tee_thread.join();
}

void StartOutputTee() {
  std::string path;
  if (const char* env = getenv("DB_BENCH_LOG_FILE")) {
    path = env;
  } else {
    char name[64];
    time_t now = time(nullptr);
    strftime(name, sizeof(name), "db_bench_%Y%m%d_%H%M%S.log",
             localtime(&now));
    path = name;
  }
  int log_fd = open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
  int fds[2];
  if (log_fd < 0 || pipe(fds) != 0) {
    fprintf(stderr, "[db_bench] 无法创建输出日志 %s，仅输出到终端\n",
            path.c_str());
    if (log_fd >= 0) close(log_fd);
    return;
  }
  fprintf(stderr, "[db_bench] 输出同时写入 %s\n", path.c_str());
  tee_saved_out = dup(STDOUT_FILENO);
  tee_saved_err = dup(STDERR_FILENO);
  const int term_fd = tee_saved_out;
  const int read_fd = fds[0];
  tee_thread = std::thread([read_fd, term_fd, log_fd]() {
    char buf[1 << 16];
    ssize_t n;
    while ((n = read(read_fd, buf, sizeof(buf))) > 0) {
      WriteAll(term_fd, buf, n);
      WriteAll(log_fd, buf, n);
    }
    close(read_fd);
    close(log_fd);
  });
  dup2(fds[1], STDOUT_FILENO);
  dup2(fds[1], STDERR_FILENO);
  close(fds[1]);
  setvbuf(stdout, nullptr, _IOLBF, 0);
  tee_running = true;
  atexit(StopOutputTee);
}

}  // namespace

int main(int argc, char** argv) {
  StartOutputTee();
  int ret = ROCKSDB_NAMESPACE::db_bench_tool(argc, argv);
  StopOutputTee();
  return ret;
}
#endif  // GFLAGS
