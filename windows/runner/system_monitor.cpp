#include "system_monitor.h"

#include <pdhmsg.h>
#include <wbemidl.h>
#include <wrl/client.h>

#include <flutter/standard_method_codec.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <thread>

namespace {

using Microsoft::WRL::ComPtr;
using Bstr = std::unique_ptr<OLECHAR, decltype(&SysFreeString)>;

Bstr MakeBstr(const wchar_t* text) {
  return Bstr(SysAllocString(text), &SysFreeString);
}

std::optional<double> QueryTemperature(IWbemLocator* locator,
                                       const wchar_t* namespace_name,
                                       const wchar_t* query,
                                       const wchar_t* property,
                                       bool from_acpi) {
  const auto wmi_namespace = MakeBstr(namespace_name);
  ComPtr<IWbemServices> services;
  if (FAILED(locator->ConnectServer(wmi_namespace.get(), nullptr, nullptr,
                                    nullptr, WBEM_FLAG_CONNECT_USE_MAX_WAIT,
                                    nullptr, nullptr, &services))) {
    return std::nullopt;
  }
  if (FAILED(CoSetProxyBlanket(services.Get(), RPC_C_AUTHN_WINNT,
                               RPC_C_AUTHZ_NONE, nullptr,
                               RPC_C_AUTHN_LEVEL_CALL,
                               RPC_C_IMP_LEVEL_IMPERSONATE, nullptr, EOAC_NONE))) {
    return std::nullopt;
  }

  const auto language = MakeBstr(L"WQL");
  const auto statement = MakeBstr(query);
  ComPtr<IEnumWbemClassObject> results;
  if (FAILED(services->ExecQuery(language.get(), statement.get(),
                                 WBEM_FLAG_FORWARD_ONLY |
                                     WBEM_FLAG_RETURN_IMMEDIATELY,
                                 nullptr, &results))) {
    return std::nullopt;
  }

  std::optional<double> hottest;
  while (true) {
    ComPtr<IWbemClassObject> sensor;
    ULONG count = 0;
    if (results->Next(1000, 1, &sensor, &count) != WBEM_S_NO_ERROR ||
        count == 0) {
      return hottest;
    }

    VARIANT value;
    VariantInit(&value);
    if (SUCCEEDED(sensor->Get(property, 0, &value, nullptr, nullptr)) &&
        value.vt != VT_EMPTY && value.vt != VT_NULL &&
        SUCCEEDED(VariantChangeType(&value, &value, 0, VT_R8))) {
      const double celsius = from_acpi ? value.dblVal / 10.0 - 273.15
                                       : value.dblVal;
      if (std::isfinite(celsius) && celsius >= -40 && celsius <= 150 &&
          (!hottest || celsius > *hottest)) {
        hottest = celsius;
      }
    }
    VariantClear(&value);
  }
}

std::optional<double> ReadCpuTemperature() {
  ComPtr<IWbemLocator> locator;
  if (FAILED(CoCreateInstance(CLSID_WbemLocator, nullptr, CLSCTX_INPROC_SERVER,
                              IID_PPV_ARGS(&locator)))) {
    return std::nullopt;
  }

  // Hardware monitor data identifies CPU sensors by their parent device.
  const auto temperature = QueryTemperature(
      locator.Get(), L"ROOT\\LibreHardwareMonitor",
      L"SELECT Value FROM Sensor WHERE SensorType = 'Temperature' "
      L"AND Parent LIKE '/%cpu/%' AND NOT Name LIKE '%Distance to TjMax%'",
      L"Value", false);
  if (temperature) {
    return temperature;
  }

  // Generic firmware thermal zones can describe other components.
  return QueryTemperature(
      locator.Get(), L"ROOT\\WMI",
      L"SELECT CurrentTemperature FROM MSAcpi_ThermalZoneTemperature "
      L"WHERE Active = TRUE AND InstanceName LIKE '%CPU%'",
      L"CurrentTemperature", true);
}

}  // namespace

SystemMonitor::~SystemMonitor() {
  Stop();
}

void SystemMonitor::Register(flutter::BinaryMessenger* messenger) {
  flutter::MethodChannel<> channel(
      messenger, "packfoundry/system_monitor",
      &flutter::StandardMethodCodec::GetInstance());
  channel.SetMethodCallHandler([this](const auto& call, auto result) {
    if (call.method_name() == "sample") {
      result->Success(Sample());
    } else if (call.method_name() == "stop") {
      Stop();
      result->Success();
    } else {
      result->NotImplemented();
    }
  });
}

void SystemMonitor::Stop() {
  if (cpu_query_) {
    PdhCloseQuery(cpu_query_);
    cpu_query_ = nullptr;
    cpu_counter_ = nullptr;
  }
  temperature_.reset();
  discard_temperature_read_ = temperature_read_.valid();
  next_temperature_read_ = {};
}

flutter::EncodableValue SystemMonitor::Sample() {
  flutter::EncodableMap readings;
  if (const auto cpu = SampleCpuPercent()) {
    readings[flutter::EncodableValue("cpuPercent")] =
        flutter::EncodableValue(*cpu);
  }
  MEMORYSTATUSEX memory{};
  memory.dwLength = sizeof(memory);
  if (GlobalMemoryStatusEx(&memory)) {
    readings[flutter::EncodableValue("memoryPercent")] =
        flutter::EncodableValue(static_cast<double>(memory.dwMemoryLoad));
  }
  if (const auto temperature = SampleCpuTemperature()) {
    readings[flutter::EncodableValue("cpuTemperature")] =
        flutter::EncodableValue(*temperature);
  }
  return flutter::EncodableValue(std::move(readings));
}

std::optional<double> SystemMonitor::SampleCpuPercent() {
  if (!cpu_query_) {
    if (PdhOpenQueryW(nullptr, 0, &cpu_query_) != ERROR_SUCCESS) {
      return std::nullopt;
    }
    constexpr wchar_t kCpuCounter[] =
        L"\\Processor Information(_Total)\\% Processor Time";
    if (PdhAddEnglishCounterW(cpu_query_, kCpuCounter, 0, &cpu_counter_) !=
        ERROR_SUCCESS) {
      PdhCloseQuery(cpu_query_);
      cpu_query_ = nullptr;
      return std::nullopt;
    }
  }
  PDH_FMT_COUNTERVALUE value{};
  if (PdhCollectQueryData(cpu_query_) == ERROR_SUCCESS &&
      PdhGetFormattedCounterValue(cpu_counter_, PDH_FMT_DOUBLE, nullptr,
                                  &value) == ERROR_SUCCESS &&
      (value.CStatus == PDH_CSTATUS_VALID_DATA ||
       value.CStatus == PDH_CSTATUS_NEW_DATA) &&
      std::isfinite(value.doubleValue)) {
    return std::clamp(value.doubleValue, 0.0, 100.0);
  }
  return std::nullopt;
}

std::optional<double> SystemMonitor::SampleCpuTemperature() {
  using namespace std::chrono_literals;
  if (temperature_read_.valid() &&
      temperature_read_.wait_for(0s) == std::future_status::ready) {
    const auto reading = temperature_read_.get();
    if (!discard_temperature_read_) {
      temperature_ = reading;
    }
  }

  const auto now = std::chrono::steady_clock::now();
  if (!temperature_read_.valid() && now >= next_temperature_read_) {
    discard_temperature_read_ = false;
    next_temperature_read_ = now + 5s;
    // WMI can block. The worker owns the request and never accesses the window.
    std::packaged_task<std::optional<double>()> read([] {
      if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) {
        return std::optional<double>{};
      }
      const auto result = ReadCpuTemperature();
      CoUninitialize();
      return result;
    });
    temperature_read_ = read.get_future();
    std::thread(std::move(read)).detach();
  }
  return temperature_;
}
