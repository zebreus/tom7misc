
#include "process-util.h"

#include <cstdio>
#include <optional>
#include <stdio.h>
#include <string>
#include <vector>
#include <span>
#include <string_view>

using namespace std;

#if defined(WIN32) || defined(__MINGW32__) || defined(__MINGW64__)
#define ON_WINDOWS 1
#else
#undef ON_WINDOWS
#endif

#if ON_WINDOWS
// Non-standard mode that may cause linux glibc to fail.
# define POPEN_MODE "rb"
#else
# define POPEN_MODE "r"
#endif

#if ON_WINDOWS
# include <windows.h>
#else
# include <spawn.h>
# include <sys/types.h>
# include <sys/wait.h>
# include <unistd.h>
extern char **environ;
#endif


// popen() does kind of work on windows, but some characters
// cannot be piped through to the process.
std::optional<string> ProcessUtil::GetOutput(const string &cmd) {
  string ret;

  FILE *f = popen(cmd.c_str(), POPEN_MODE);
  if (f == nullptr) return {};

  int count = 0;
  static constexpr int CHUNK_SIZE = 256;
  char buf[CHUNK_SIZE];
  while ((count = fread(buf, 1, CHUNK_SIZE, f))) {
    ret.append(buf, count);
    // Short reads are technically OK; just try again.
  }

  pclose(f);

  return {ret};
}


#if ON_WINDOWS
namespace {
// Quote a single command-line argument according to MSVCRT /
// CommandLineToArgvW parsing rules.
void AppendWindowsQuotedArg(std::string_view arg, std::string *out) {
  if (!arg.empty() &&
      arg.find_first_of(" \t\n\v\"") == std::string_view::npos) {
    out->append(arg);
    return;
  }

  out->push_back('"');
  for (size_t i = 0; i < arg.size(); ) {
    size_t num_backslashes = 0;
    while (i < arg.size() && arg[i] == '\\') {
      num_backslashes++;
      i++;
    }

    if (i == arg.size()) {
      // Escape all trailing backslashes before the closing quote.
      out->append(num_backslashes * 2, '\\');
      break;
    } else if (arg[i] == '"') {
      // Escape all backslashes and the following quote.
      out->append(num_backslashes * 2 + 1, '\\');
      out->push_back('"');
      i++;
    } else {
      // Backslashes aren't followed by a quote, so they are literal.
      out->append(num_backslashes, '\\');
      out->push_back(arg[i]);
      i++;
    }
  }
  out->push_back('"');
}
}  // namespace
#endif

int ProcessUtil::Spawn(
    std::string_view p, std::span<const std::string_view> args) {
#if ON_WINDOWS
  std::string cmdline;
  AppendWindowsQuotedArg(p, &cmdline);
  for (std::string_view arg : args) {
    cmdline.push_back(' ');
    AppendWindowsQuotedArg(arg, &cmdline);
  }

  STARTUPINFOA si;
  ZeroMemory(&si, sizeof(si));
  si.cb = sizeof(si);

  PROCESS_INFORMATION pi;
  ZeroMemory(&pi, sizeof(pi));

  // Passing nullptr for lpApplicationName searches PATH for the first
  // token in cmdline.
  if (!CreateProcessA(nullptr, cmdline.data(), nullptr, nullptr,
                      /*bInheritHandles=*/FALSE, 0, nullptr, nullptr,
                      &si, &pi)) {
    return -1;
  }

  WaitForSingleObject(pi.hProcess, INFINITE);

  DWORD exit_code = 0;
  bool got_code = GetExitCodeProcess(pi.hProcess, &exit_code);

  CloseHandle(pi.hProcess);
  CloseHandle(pi.hThread);

  return got_code ? static_cast<int>(exit_code) : -1;

#else
  // POSIX. Need to copy the string views to C strings. Note that
  // posix_spawnp wants `char *` even though it doesn't modify
  // the strings, so our copies are mutable and we pass data()
  // instead of c_str().
  std::string prog(p);
  std::vector<std::string> arg_strings;
  std::vector<char *> argv;
  arg_strings.reserve(args.size());
  argv.reserve(args.size() + 2);
  argv.push_back(prog.data());
  for (std::string_view sv : args) {
    arg_strings.emplace_back(sv);
    argv.push_back(arg_strings.back().data());
  }
  argv.push_back(nullptr);

  pid_t pid = 0;
  if (posix_spawnp(&pid, prog.c_str(), nullptr, nullptr,
                   argv.data(), environ) != 0) {
    return -1;
  }

  int status = 0;
  if (waitpid(pid, &status, 0) == -1) {
    return -1;
  }
  if (WIFEXITED(status)) {
    return WEXITSTATUS(status);
  }
  return -1;
#endif
}
