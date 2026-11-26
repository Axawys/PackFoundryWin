#include "utils.h"

#include <flutter_windows.h>
#include <io.h>
#include <shlobj.h>
#include <stdio.h>
#include <windows.h>

#include <filesystem>
#include <iostream>

void MigrateLegacyPreferences() {
  PWSTR roaming_path = nullptr;
  if (FAILED(::SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr,
                                    &roaming_path))) {
    return;
  }
  const auto company_path = std::filesystem::path(roaming_path) / L"com.example";
  ::CoTaskMemFree(roaming_path);

  constexpr wchar_t kPreferencesFile[] = L"shared_preferences.json";
  const auto destination = company_path / L"PackLatch" / kPreferencesFile;
  std::error_code error;
  if (std::filesystem::exists(destination, error) || error) {
    return;
  }

  for (const auto* product : {L"PackFoundry", L"pack_foundry"}) {
    const auto source = company_path / product / kPreferencesFile;
    if (!std::filesystem::is_regular_file(source, error)) {
      continue;
    }

    const auto directory = destination.parent_path();
    std::filesystem::create_directories(directory, error);
    wchar_t temporary_file[MAX_PATH];
    if (error ||
        !::GetTempFileNameW(directory.c_str(), L"pl", 0, temporary_file)) {
      return;
    }

    // Publish a complete copy without replacing settings created by another
    // instance. Keep the original file for older versions of the application.
    if (::CopyFileW(source.c_str(), temporary_file, FALSE) &&
        ::MoveFileExW(temporary_file, destination.c_str(), MOVEFILE_WRITE_THROUGH)) {
      return;
    }
    ::DeleteFileW(temporary_file);
    return;
  }
}

void CreateAndAttachConsole() {
  if (::AllocConsole()) {
    FILE *unused;
    if (freopen_s(&unused, "CONOUT$", "w", stdout)) {
      _dup2(_fileno(stdout), 1);
    }
    if (freopen_s(&unused, "CONOUT$", "w", stderr)) {
      _dup2(_fileno(stdout), 2);
    }
    std::ios::sync_with_stdio();
    FlutterDesktopResyncOutputStreams();
  }
}

std::vector<std::string> GetCommandLineArguments() {
  // Convert the UTF-16 command line arguments to UTF-8 for the Engine to use.
  int argc;
  wchar_t** argv = ::CommandLineToArgvW(::GetCommandLineW(), &argc);
  if (argv == nullptr) {
    return std::vector<std::string>();
  }

  std::vector<std::string> command_line_arguments;

  // Skip the first argument as it's the binary name.
  for (int i = 1; i < argc; i++) {
    command_line_arguments.push_back(Utf8FromUtf16(argv[i]));
  }

  ::LocalFree(argv);

  return command_line_arguments;
}

std::string Utf8FromUtf16(const wchar_t* utf16_string) {
  if (utf16_string == nullptr) {
    return std::string();
  }
  // First, find the length of the string with a safe upper bound (CWE-126).
  // UNICODE_STRING_MAX_CHARS (32767) is the maximum length of a UNICODE_STRING.
  int input_length = static_cast<int>(wcsnlen(utf16_string, UNICODE_STRING_MAX_CHARS));
  // Now use that bounded length to determine the required buffer size.
  // When an explicit length is passed, WideCharToMultiByte does not include
  // the null terminator in its returned size.
  int target_length = ::WideCharToMultiByte(
      CP_UTF8, WC_ERR_INVALID_CHARS, utf16_string,
      input_length, nullptr, 0, nullptr, nullptr);
  std::string utf8_string;
  if (target_length == 0 || static_cast<size_t>(target_length) > utf8_string.max_size()) {
    return utf8_string;
  }
  utf8_string.resize(target_length);
  int converted_length = ::WideCharToMultiByte(
      CP_UTF8, WC_ERR_INVALID_CHARS, utf16_string,
      input_length, utf8_string.data(), target_length, nullptr, nullptr);
  if (converted_length == 0) {
    return std::string();
  }
  return utf8_string;
}
