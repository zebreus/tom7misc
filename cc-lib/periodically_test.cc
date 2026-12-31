
#include "periodically.h"

#include <atomic>
#include <cstdio>
#include <thread>
#include <vector>

#include "base/logging.h"
#include "base/print.h"
#include "timer.h"

// We could do better here (e.g. see how much total time is taken)
// but for now you need to watch to see that we get about 4 a second.
static void WatchTest() {
  Periodically pe(0.25);
  int count = 0;
  Timer run_timer;
  while (count < 10) {
    if (pe.ShouldRun()) {
      Print("{}\n", count);
      count++;
    }
  }

  double sec = run_timer.Seconds();
  Print("Took {:.2f} sec. Expect 2.25.\n", sec);
  // Would be more wrong for this to be too low than too high.
  CHECK(sec >= 1.75 && sec < 6.0) << sec;
}

static void ThreadedWatchTest() {
  Periodically pe(0.125);
  std::atomic<int> count{0};
  Timer run_timer;
  std::vector<std::thread> threads;
  for (int i = 0; i < 50; i++)
    threads.emplace_back([&pe, &count]() {
        while (count.load() < 20) {
          if (pe.ShouldRun()) {
            Print("{}\n", count.load());
            count++;
          }
        }
      });
  for (auto &th : threads) th.join();
  threads.clear();

  double sec = run_timer.Seconds();
  Print("Took {:.2f} sec. Expect ~2.25.\n", sec);
  // Would be more wrong for this to be too low than too high.
  CHECK(sec >= 1.75 && sec < 6.0) << sec;
}

// Regression: This used to take the mutex while already holding it.
static void SetPeriod() {
  Print("SetPeriod test.\n");
  Periodically p(0.1);
  p.SetPeriod(0.2);
  bool done = false;
  while (!done) {
    p.RunIf([&]{
        done = true;
    });
  }
}


int main(int argc, char **argv) {
  WatchTest();

  ThreadedWatchTest();
  SetPeriod();

  printf("OK\n");
  return 0;
}
