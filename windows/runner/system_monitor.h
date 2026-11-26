#ifndef RUNNER_SYSTEM_MONITOR_H_
#define RUNNER_SYSTEM_MONITOR_H_

#include <windows.h>
#include <pdh.h>

#include <flutter/method_channel.h>

#include <chrono>
#include <future>
#include <optional>

class SystemMonitor {
 public:
  ~SystemMonitor();

  void Register(flutter::BinaryMessenger* messenger);
  void Stop();

 private:
  flutter::EncodableValue Sample();
  std::optional<double> SampleCpuPercent();
  std::optional<double> SampleCpuTemperature();

  PDH_HQUERY cpu_query_ = nullptr;
  PDH_HCOUNTER cpu_counter_ = nullptr;
  std::chrono::steady_clock::time_point next_temperature_read_{};
  std::future<std::optional<double>> temperature_read_;
  std::optional<double> temperature_;
  bool discard_temperature_read_ = false;
};

#endif  // RUNNER_SYSTEM_MONITOR_H_
