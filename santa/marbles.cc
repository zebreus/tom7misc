
#include <algorithm>
#include <deque>
#include <format>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "ansi.h"
#include "base/print.h"
#include "color-util.h"
#include "image.h"
#include "inline-vector.h"
#include "mov-recorder.h"
#include "pcg.h"
#include "randutil.h"
#include "status-bar.h"
#include "threadutil.h"
#include "periodically.h"

// Simple "Secret Santa" with marbles:
// Each player contributes two marbles. They know which marbles
// are theirs. Nobody else knows. Everyone sees the same public, uniformly
// random ordering for the marbles. Each player simultaneously declares
// one of their two marbles to belong to them (using one of the policies
// below). Then everyone computes the assignment (of giver to receiver)
// using the same function of the shared state (and their own knowledge
// of their secret marble). The code below simulates this with various
// policies and assignment functions.

// Nonzero integer. They come in pairs of x and -x.
using Marble = int;

struct RevealPolicy {
  virtual std::string_view Name() const = 0;
  virtual bool Reveal(const std::vector<Marble> &marbles, int idx1, int idx2) const = 0;
  virtual ~RevealPolicy() {}
};

// Apply policy to reveal your marble.
// The positive marble is the one that's revealed,
// so we express our choice by swapping our marbles
// (if the policy returns true). We don't get any
// other information because all of the other marbles
// definitionally have unknown origin. Called with idx1 < idx2.

// This one never swaps, as though we picked the marble
// to reveal ahead of time.
struct RevealFixed : public RevealPolicy {
  std::string_view Name() const override { return "fixed"; }
  bool Reveal(const std::vector<Marble> &marbles, int idx1, int idx2) const override {
    return false;
  }
};

// If the marbles are adjacent (modularly) then reveal the
// first one.
struct RevealNotAdjacent : public RevealPolicy {
  std::string_view Name() const override { return "not-adj"; }
  bool Reveal(const std::vector<Marble> &marbles, int idx1, int idx2) const override {
    bool adjacent = (idx1 + 1) % marbles.size() == idx2;
    int m1 = marbles[idx1];
    int m2 = marbles[idx2];
    CHECK((m1 < 0 && m2 > 0) ||
          (m1 > 0 && m2 < 0));
    // swap in just this situation
    if (adjacent && m1 < 0) return true;
    return false;
  }
};

// There are two gaps between marbles (considered modularly): The
// short gap and the long gap. This reveals the marble at the
// beginning of the short gap.
struct RevealShort : public RevealPolicy {
  std::string_view Name() const override { return "short"; }
  bool Reveal(const std::vector<Marble> &marbles, int idx1, int idx2) const override {
    int n = marbles.size();
    int m1 = marbles[idx1];
    int m2 = marbles[idx2];
    CHECK((m1 < 0 && m2 > 0) ||
          (m1 > 0 && m2 < 0));

    int dist1 = idx2 - idx1;
    int dist2 = n - dist1;

    if (dist1 < dist2) {
      return m1 < 0;
    } else if (dist2 < dist1) {
      return m2 < 0;
    } else {
      // In a tie, choose arbitrarily.
      return false;
    }
  }
};

// Same, but for
struct RevealLong : public RevealPolicy {
  std::string_view Name() const override { return "long"; }
  bool Reveal(const std::vector<Marble> &marbles, int idx1, int idx2) const override {
    return !sh.Reveal(marbles, idx1, idx2);
  }

 private:
  const RevealShort sh;
};

// Policy for extracting the assignment (as edges from (giver, receiver))
// from the marbles.
struct AssignmentPolicy {
  virtual std::string_view Name() const = 0;
  virtual std::vector<std::pair<int, int>> GetAssignment(
      int num_players,
      const std::vector<int> &marbles) const = 0;
  virtual ~AssignmentPolicy() {}
};

struct AssignOrdered : public AssignmentPolicy  {
  std::string_view Name() const override { return "ordered"; }
  std::vector<std::pair<int, int>> GetAssignment(
      int num_players,
      const std::vector<int> &marbles) const override {
    CHECK(marbles.size() == num_players * 2);
    std::vector<int> declared, secret;
    declared.reserve(num_players);
    secret.reserve(num_players);
    for (int m : marbles) {
      if (m < 0) secret.push_back(m);
      else declared.push_back(m);
    }

    std::vector<std::pair<int, int>> ret;
    ret.reserve(num_players);

    // Each player computes their position in the secret list,
    // and that tells them the position of their recipient in
    // the declared list.
    for (int pos = 0; pos < secret.size(); pos++) {
      int giver = -secret[pos];
      int receiver = declared[pos];
      ret.push_back({giver, receiver});
    }

    return ret;
  }
};

// Assignment policy: Consider secret marbles to be "open parens"
// and declared marbles to be "close parens". Think of the string
// momentarily as a cylic loop with the same number of open and close
// parentheses. There is always a position in this loop where we
// can begin and read off a balanced parenthesis string (where the
// running total of open - close is nonnegative). Choose the first
// such position. This string gives us the assignment: The owner
// of the secret marble (open paren) gives to the owner of the
// declared marble (matching close paren).
struct AssignParen : public AssignmentPolicy {
  std::string_view Name() const override { return "paren"; }
  std::vector<std::pair<int, int>> GetAssignment(
      int num_players,
      const std::vector<int> &marbles) const override {
    CHECK(marbles.size() == num_players * 2);
    int n = num_players * 2;

    int current_sum = 0;
    int min_sum = 0;
    int min_idx = -1;
    for (int i = 0; i < n; i++) {
      current_sum += (marbles[i] < 0 ? 1 : -1);
      if (current_sum < min_sum) {
        min_sum = current_sum;
        min_idx = i;
      }
    }

    int start_idx = min_idx + 1;

    std::vector<std::pair<int, int>> ret;
    ret.reserve(num_players);
    std::vector<int> open_stack;
    open_stack.reserve(num_players);

    for (int i = 0; i < n; i++) {
      int idx = (start_idx + i) % n;
      int m = marbles[idx];
      if (m < 0) {
        open_stack.push_back(-m);
      } else {
        CHECK(!open_stack.empty());
        int giver = open_stack.back();
        open_stack.pop_back();
        int receiver = m;
        ret.push_back({giver, receiver});
      }
    }

    return ret;
  }
};



struct AssignRepair : public AssignmentPolicy {
  std::string_view Name() const override { return "repair"; }
  std::vector<std::pair<int, int>> GetAssignment(
      int num_players,
      const std::vector<int> &marbles) const override {

    // Take the same "matching parenthesis" matching as above,
    // using the first rotation that never goes negative.

    // Edge between giver and receiver. A relative offset. Points
    // forward (positive) for giving marbles (private) or backwards
    // (negative) for receiving marbles (declared).
    std::vector<int> edge;

    const int n = num_players * 2;
    CHECK(marbles.size() == n);
    edge.resize(n, 0);

    int current_sum = 0;
    int min_sum = 0;
    int min_idx = -1;
    for (int i = 0; i < n; i++) {
      current_sum += (marbles[i] < 0 ? 1 : -1);
      if (current_sum < min_sum) {
        min_sum = current_sum;
        min_idx = i;
      }
    }

    int start_idx = min_idx + 1;

    std::vector<int> open_stack;
    open_stack.reserve(num_players);

    for (int i = 0; i < n; i++) {
      int idx = (start_idx + i) % n;
      int m = marbles[idx];
      if (m < 0) {
        open_stack.push_back(i);
      } else {
        CHECK(!open_stack.empty());
        int open_i = open_stack.back();
        open_stack.pop_back();
        int dist = i - open_i;
        int open_idx = (start_idx + open_i) % n;
        edge[open_idx] = dist;
        edge[idx] = -dist;
      }
    }

    // Now we have an assignment, but we want to reduce the
    // probability of self-assignment. We do that by shortening edges
    // that are too long (we ask that participants reveal the marble
    // that makes the gap after that marble longest, meaning that the
    // n/2-1 marbles after them are not their own). We need a
    // deterministic algorithm.

    int attempts_left = num_players * num_players;

    // An edge of this length might be a self-edge.
    const int UNSAFE_EDGE = num_players;

    auto SetFwdEdge = [&edge, n](int idx, int len) {
        CHECK(idx >= 0 && idx < n);
        // 0-length edges are prohibited.
        CHECK(len > 0 && len < n - 1);

        edge[idx] = len;
        edge[(idx + len) % n] = -len;
      };


    while (attempts_left--) {
      // Collect all unsafe forward edges, so that we can
      // continue through the list even if an early one cannot
      // currently be repaired.
      std::vector<int> unsafe;
      for (int i = 0; i < edge.size(); i++) {
        CHECK(edge[i] != 0);
        if (edge[i] >= UNSAFE_EDGE) {
          unsafe.push_back(i);
        }
      }

      // Success.
      if (unsafe.empty()) break;

      // Try longest unsafe edges first, breaking ties by the
      // earliest (in original marble order).
      std::sort(unsafe.begin(), unsafe.end(),
                [&edge](int a, int b) {
                  if (edge[a] != edge[b]) return edge[a] > edge[b];
                  return a < b;
                });

      const bool improved = [&]{
        for (int neediest_idx : unsafe) {
          // Now we swap the edge to make it shorter.
          // There are multiple ways we could do this, but an easy
          // way to know we are making it shorter (without creating
          // a new problem) is to swap it with a pair that is
          // contained entirely within the interval. So try that
          // first.

          constexpr bool ONLY_CONSERVATIVE = false;

          if (ONLY_CONSERVATIVE) {
            const int long_edge = neediest_idx;
            const int long_edge_len = edge[long_edge];
            for (int i = 1; i < long_edge_len; i++) {
              int cand = (long_edge + i) % n;
              const int cand_len = edge[cand];
              // forward edges only
              if (cand_len > 0) {
                if (i + cand_len < long_edge_len) {
                  // Useful swap. Take it.
                  SetFwdEdge(neediest_idx, i + cand_len);
                  SetFwdEdge(cand, long_edge_len - i);
                  return true;
                }
              }
            }

          } else {
            // As above, but swap with the candidate that
            // minimizes the two lengths after the swap.
            //   We could use:
            //     * The sum (this is just the candidate's length)
            //     * Sum of squares
            //     * Max
            enum Metric {
              MINIMIZE_SUM,
              MINIMIZE_SUM_SQ,
              MINIMIZE_MAX,
            };
            constexpr Metric METRIC = MINIMIZE_SUM;

            const int long_edge = neediest_idx;
            const int long_edge_len = edge[long_edge];
            int best_i = -1;
            int best_sum = n * 2 + 1;
            for (int i = 1; i < long_edge_len; i++) {
              int cand = (long_edge + i) % n;
              const int cand_len = edge[cand];

              // forward edges only
              if (cand_len > 0) {
                if (i + cand_len < long_edge_len) {
                  int new_len1 = i + cand_len;
                  int new_len2 = long_edge_len - i;
                  // The sum of the above is just cand_len.
                  int sum = [&]{
                      switch (METRIC) {
                      case MINIMIZE_SUM: return cand_len;
                      case MINIMIZE_SUM_SQ:
                        return new_len1 * new_len1 + new_len2 * new_len2;
                      case MINIMIZE_MAX: return std::max(new_len1, new_len2);
                      default:
                        LOG(FATAL) << "Bad metric?";
                        return 0;
                      }
                    }();

                  if (best_i == -1 || sum < best_sum) {
                    best_i = i;
                    best_sum = sum;
                  }
                }
              }
            }

            if (best_i != -1) {
              int cand = (long_edge + best_i) % n;
              const int cand_len = edge[cand];
              SetFwdEdge(neediest_idx, best_i + cand_len);
              SetFwdEdge(cand, long_edge_len - best_i);
              return true;
            }
          }

          // TODO: Can have other fallback policies here.
        }
        return false;
      }();

      // Nothing could be improved.
      if (!improved) break;
    }

    std::vector<std::pair<int, int>> ret;
    ret.reserve(num_players);
    for (int i = 0; i < n; i++) {
      if (edge[i] > 0) {
        int giver = -marbles[i];
        int receiver = marbles[(i + edge[i]) % n];
        CHECK(giver > 0 && receiver > 0);
        ret.push_back({giver, receiver});
      }
    }

    return ret;
  }
};

// Like AssignParen, but using a queue instead of a stack.
// This will naturally produce shorter edges in the first place.
// So we have e.g.  ((()())())((()))
//                  abcAdBCeDEfghFGH
// Since (when participants are compliant) the gap is always <= n,
// the worst case is
//              88888888
//      (((((((())))))))
//      abcdefghABCDEFGH
// where everybody has a self-gift! But you can get self-gifts
// without that pessimal arrangement:
//
//          4    8887777
//      (((()(((()))))))
//      abcdAefghBCDEFGH
//
// basically if the running count reaches n, you're in trouble.
//
//
// How often does this occur? The denominator is the nth catalan
// numbers (number of sequences with balanced parentheses).
//
// The numerator counts all sequences that fail. These are also
// balanced parenthesis sequences.
//
// say failures(len, depth) is the number of distinct strings of
// length 2*len that reach the given depth or higher. Then we have
// a recurrence: ... TODO: give to mathematician

struct AssignFIFO : public AssignmentPolicy {
  std::string_view Name() const override { return "fifo"; }
  std::vector<std::pair<int, int>> GetAssignment(
      int num_players,
      const std::vector<int> &marbles) const override {
    CHECK(marbles.size() == num_players * 2);
    int n = num_players * 2;

    int current_sum = 0;
    int min_sum = 0;
    int min_idx = -1;
    for (int i = 0; i < n; i++) {
      current_sum += (marbles[i] < 0 ? 1 : -1);
      if (current_sum < min_sum) {
        min_sum = current_sum;
        min_idx = i;
      }
    }

    int start_idx = min_idx + 1;

    std::vector<std::pair<int, int>> ret;
    ret.reserve(num_players);
    std::deque<int> open_queue;

    for (int i = 0; i < n; i++) {
      int idx = (start_idx + i) % n;
      int m = marbles[idx];
      if (m < 0) {
        open_queue.push_back(-m);
      } else {
        CHECK(!open_queue.empty());
        int giver = open_queue.front();
        open_queue.pop_front();
        int receiver = m;
        ret.push_back({giver, receiver});
      }
    }

    return ret;
  }
};

struct SimResult {
  int valid = 0;
  int self_recipient = 0;
  int mutual_gift = 0;
  int single_cycle = 0;
};

static SimResult SimulateOne(const RevealPolicy *rpolicy,
                             const AssignmentPolicy *apolicy,
                             int num_players,
                             uint64_t seed,
                             int num_rounds = 100000) {
  PCG32 pcg(seed);
  std::vector<int> marbles;

  int valid_rounds = 0;
  int self_recipient_rounds = 0;
  int single_cycle_rounds = 0;
  int mutual_gift_rounds = 0;

  for (int p = 1; p <= num_players; p++) {
    marbles.push_back(p);
    marbles.push_back(-p);
  }
  for (int round = 0; round < num_rounds; round++) {
    Shuffle(&pcg, &marbles);

    for (int p = 1; p <= num_players; p++) {
      InlineVector<int> v;
      for (int i = 0; i < num_players * 2; i++) {
        if (marbles[i] == p || marbles[i] == -p) {
          v.push_back(i);
        }
      }

      CHECK(v.size() == 2 && v[0] < v[1]) << "Bug";
      if (rpolicy->Reveal(marbles, v[0], v[1])) {
        std::swap(marbles[v[0]], marbles[v[1]]);
      }
    }

    std::vector<std::pair<int, int>> assignment =
      apolicy->GetAssignment(num_players, marbles);

    std::vector<int> next_node(num_players + 1, 0);
    bool has_self_recipient = false;
    std::vector<int> in_degree(num_players + 1, 0);
    std::vector<int> out_degree(num_players + 1, 0);
    for (const std::pair<int, int> &edge : assignment) {
      next_node[edge.first] = edge.second;
      out_degree[edge.first]++;
      in_degree[edge.second]++;
      if (edge.first == edge.second) {
        has_self_recipient = true;
      }
    }

    bool is_valid = true;
    for (int i = 1; i <= num_players; i++) {
      if (in_degree[i] != 1 || out_degree[i] != 1) {
        is_valid = false;
        break;
      }
    }
    if (is_valid) {
      valid_rounds++;
    }

    if (has_self_recipient) {
      self_recipient_rounds++;
    }

    int cycle_length = 0;
    int current = 1;
    while (current != 0 && cycle_length < num_players) {
      current = next_node[current];
      cycle_length++;
      if (current == 1) {
        break;
      }
    }
    if (cycle_length == num_players && current == 1) {
      single_cycle_rounds++;
    }

    bool has_mutual = false;
    for (int i = 1; i <= num_players; i++) {
      int recipient = next_node[i];
      if (recipient != i && next_node[recipient] == i) {
        has_mutual = true;
        break;
      }
    }
    if (has_mutual) {
      mutual_gift_rounds++;
    }
  }

  return SimResult{
    .valid = valid_rounds,
    .self_recipient = self_recipient_rounds,
    .mutual_gift = mutual_gift_rounds,
    .single_cycle = single_cycle_rounds,
  };
}

static void SimulateAll() {

  std::vector<std::unique_ptr<RevealPolicy>> rpolicies;
  rpolicies.emplace_back(new RevealShort);
  rpolicies.emplace_back(new RevealLong);
  rpolicies.emplace_back(new RevealFixed);
  rpolicies.emplace_back(new RevealNotAdjacent);

  std::vector<std::unique_ptr<AssignmentPolicy>> apolicies;
  apolicies.emplace_back(new AssignFIFO);
  apolicies.emplace_back(new AssignParen);
  apolicies.emplace_back(new AssignOrdered);
  // This is indisistinguishable from FIFO in the plot
  // apolicies.emplace_back(new AssignRepair);

  struct LegendEntry {
    std::string name;
    uint32_t color = 0;
    double mean_y = 0.0;
  };

  std::vector<LegendEntry> entries;
  int max_legend_len = 0;
  for (int r = 0; r < (int)rpolicies.size(); r++) {
    for (int a = 0; a < (int)apolicies.size(); a++) {
      const int idx = r * (int)apolicies.size() + a;
      CHECK(idx < (int)ColorUtil::PALETTE16_DARK.size());
      std::string name = std::format("{}+{}",
                                     rpolicies[r]->Name(),
                                     apolicies[a]->Name());
      max_legend_len = std::max(max_legend_len, (int)name.size());
      entries.push_back(LegendEntry{
        .name = std::move(name),
        .color = ColorUtil::PALETTE16_DARK[idx],
      });
    }
  }

  constexpr int LEGEND_PAD = 10;
  constexpr int SWATCH_W = 24;
  constexpr int SWATCH_H = 10;
  constexpr int SWATCH_GAP = 10;
  constexpr int LINE_GAP = 2;
  constexpr int LINE_H = ImageRGBA::TEXT2X_HEIGHT + LINE_GAP;
  constexpr int LEGEND_MARGIN = 16;

  const int legend_w =
      LEGEND_PAD * 2 + SWATCH_W + SWATCH_GAP +
      max_legend_len * ImageRGBA::TEXT2X_WIDTH;

  constexpr int WIDTH = 1920;
  constexpr int HEIGHT = 1080;
  ImageRGBA img(WIDTH, HEIGHT);
  img.Clear32(0x000000FF);
  std::mutex m;

  constexpr int TOP = 32;
  const int RIGHT = legend_w + LEGEND_MARGIN * 2;
  constexpr int LEFT = 96;
  constexpr int BOT = 52;

  const int GRAPH_WIDTH = WIDTH - LEFT - RIGHT;
  constexpr int GRAPH_HEIGHT = HEIGHT - BOT - TOP;

  constexpr int FIRST_PLAYER_BUCKET = 1;

  int64_t done = 0;

  Periodically status_per(0.25);
  StatusBar status(1);

  const int PLAYER_BUCKETS = 29;

  // Faint grey grid lines and Y-axis labels.
  constexpr uint32_t GRID_COLOR = 0x333333FF;
  for (int n = 0; n <= PLAYER_BUCKETS; n++) {
    float fx = n / (float)PLAYER_BUCKETS;
    int sx = LEFT + fx * GRAPH_WIDTH;
    img.BlendLine32(sx, TOP, sx, TOP + GRAPH_HEIGHT, GRID_COLOR);
  }

  for (int pct = 0; pct <= 100; pct += 10) {
    float fy = pct / 100.0f;
    int sy = TOP + (1.0 - fy) * GRAPH_HEIGHT;
    img.BlendLine32(LEFT, sy, LEFT + GRAPH_WIDTH, sy, GRID_COLOR);

    std::string label = std::format("{}%", pct);
    int tx = LEFT - 8 - (int)label.size() * ImageRGBA::TEXT2X_WIDTH;
    int ty = sy - ImageRGBA::TEXT2X_HEIGHT / 2;
    img.BlendText2x32(tx, ty, 0xFFFFFFFF, label);
  }

  MovRecorder rec("plot-animate.mov", WIDTH, HEIGHT);

  // Now simulate all combinations and plot them.
  ParallelComp3D(
      rpolicies.size(),
      apolicies.size(),
      PLAYER_BUCKETS,
      [&](int r, int a, int n) {
        const std::unique_ptr<RevealPolicy> &rpolicy = rpolicies[r];
        const std::unique_ptr<AssignmentPolicy> &apolicy = apolicies[a];
        const int idx = r * apolicies.size() + a;
        CHECK(idx < 16);
        uint32_t color = ColorUtil::PALETTE16_DARK[idx] & 0xFFFFFF22;

        uint64_t seed = idx * 0xBEEEEF + n;

        const int num_players = FIRST_PLAYER_BUCKET + n;

        const int ROUNDS_EACH = 2048;
        const int BUCKETS = 64;
        double sum_fy = 0.0;
        for (int b = 0; b < BUCKETS; b++) {
          seed *= 0xDECADE;
          seed++;
          SimResult res = SimulateOne(rpolicy.get(), apolicy.get(),
                                      num_players, seed, ROUNDS_EACH);
          // as "error", reducing
          float fy = res.self_recipient / (float)ROUNDS_EACH;
          sum_fy += fy;
          float fx = n / (float)PLAYER_BUCKETS;

          int sx = LEFT + fx * GRAPH_WIDTH;
          int sy = TOP + (1.0 - fy) * GRAPH_HEIGHT;

          // img.BlendFilledCircle32(sx, sy, 12, color);
          {
            MutexLock ml(&m);
            img.BlendRect32(sx, sy - 2, 16, 4, color);
          }
        }

        {
          MutexLock ml(&m);
          rec.AddFrame(img);
          if (n == PLAYER_BUCKETS - 1) {
            entries[idx].mean_y = sum_fy / BUCKETS;
          }
          done++;
          status_per.RunIf([&]{
              status.Progress(
                  done,
                  rpolicies.size() * apolicies.size() * PLAYER_BUCKETS,
                  "MARBLES");
            });
        }
      }, 8);

  for (int n = 0; n < PLAYER_BUCKETS; n++) {
    float fx = n / (float)PLAYER_BUCKETS;
    int sx = LEFT + fx * GRAPH_WIDTH;
    img.BlendText2x32(sx, HEIGHT - BOT + 16, 0xFFFFFFFF,
                      std::format("{}", FIRST_PLAYER_BUCKET + n));
  }

  // Legend to the right of the plot, ordered top-to-bottom by mean
  // value in the last bucket.
  {
    std::sort(entries.begin(), entries.end(),
              [](const LegendEntry &a, const LegendEntry &b) {
                if (a.mean_y != b.mean_y) return a.mean_y > b.mean_y;
                return a.name < b.name;
              });

    const int box_w = legend_w;
    const int box_h =
        LEGEND_PAD * 2 + (int)entries.size() * LINE_H - LINE_GAP;
    const int box_x = LEFT + GRAPH_WIDTH + LEGEND_MARGIN;
    const int box_y = TOP;

    img.BlendRect32(box_x, box_y, box_w, box_h, 0x000000CC);
    img.BlendBox32(box_x, box_y, box_w, box_h, 0x666666FF, 0x66666688);

    for (int i = 0; i < (int)entries.size(); i++) {
      const LegendEntry &entry = entries[i];
      const int row_y = box_y + LEGEND_PAD + i * LINE_H;
      const int swatch_x = box_x + LEGEND_PAD;
      const int swatch_y =
          row_y + (ImageRGBA::TEXT2X_HEIGHT - SWATCH_H) / 2;
      img.BlendRect32(swatch_x, swatch_y, SWATCH_W, SWATCH_H, entry.color);

      const int text_x = swatch_x + SWATCH_W + SWATCH_GAP;
      img.BlendText2x32(text_x, row_y, entry.color, entry.name);
    }
  }

  img.Save("plots.png");
}

// Old, single algorithm with multiple columns.
[[maybe_unused]]
static void Simulate() {
  // Configure the algorithm.
  std::unique_ptr<RevealPolicy> rpolicy(new RevealShort);
  std::unique_ptr<AssignmentPolicy> apolicy(new AssignFIFO);

  Print("Reveal: {}\tAssign: {}\n",
        rpolicy->Name(),
        apolicy->Name());

  // output in TSV format
  Print("players\tvalid\tself recpt.\tmutual gift\tsingle cycle\n");

  constexpr int ROUNDS = 1000000;
  uint64_t seed = 0xFACADE;
  for (int num_players = 3; num_players < 30; num_players++) {
    SimResult res = SimulateOne(rpolicy.get(), apolicy.get(),
                                num_players, seed,
                                ROUNDS);

    Print("{}\t{:.4f}%\t{:.4f}%\t{:.4f}%\t{:.4f}%\n",
          num_players,
          100.0 * res.valid / ROUNDS,
          100.0 * res.self_recipient / ROUNDS,
          100.0 * res.mutual_gift / ROUNDS,
          100.0 * res.single_cycle / ROUNDS);
  }
}

int main(int argc, char **argv) {
  ANSI::Init();

  SimulateAll();

  return 0;
}
