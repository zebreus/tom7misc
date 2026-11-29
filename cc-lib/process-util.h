
#ifndef _CC_LIB_PROCESS_UTIL_H
#define _CC_LIB_PROCESS_UTIL_H

#include <optional>
#include <string>
#include <span>
#include <string_view>

struct ProcessUtil {

  // Run command and wait for it to terminate. Return all its stdout
  // in a string. Returns nullopt if the command can't be executed.
  static std::optional<std::string> GetOutput(const std::string &cmd);

  // Spawn the named binary with the arguments. Wait for its completion
  // and return the exit status. On POSIX the environment is copied; note
  // that there is no thread-safe way to concurrently modify the environment!
  static int Spawn(std::string_view p, std::span<const std::string_view> args);
  static int Spawn(std::string_view p, std::span<const std::string> args);

  // TODO: Fancier versions with options, like:
  //  - after some timeout, kill the process
  //  - string to pass as stdin
  // .. and more return values like
  //  - exit status
  //  - stderr
};

#endif
