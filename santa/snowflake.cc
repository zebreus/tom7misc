
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <cmath>
#include <utility>
#include <variant>
#include <vector>

#include "svg.h"
#include "util.h"
#include "ansi.h"
#include "base/logging.h"


static constexpr int WIDTH = 1000;
static constexpr int HEIGHT = 1000;

// How many radial lines there are in 360 degrees.
static constexpr int SEGMENTS = 24;
// The number of concentric circles, including the degenerate one at r=0.
static constexpr int CIRCLES = 12;
// The kth concentric circle has diameter k * circle_diameter.
static constexpr int CIRCLE_DIAMETER = 125;
// After this concentric circle, also include quad-center grid points
// between adjacent circles and adjacent radial lines.
static constexpr int DENSE_AFTER_CIRCLE = 2;

// In a faint color, draw grid points in a polar grid, wherever one
// (or more) of the concentric lines intersects one of the circles.
// The grid points should only be retained if they are in the
// square of WIDTH * HEIGHT. The square and all of the
// concentric circles are centered at WIDTH/2, HEIGHT/2.
static void MakeTemplateSVG(std::string_view filename) {
  static_assert(SEGMENTS % 24 == 0);
  static constexpr double PI = 3.14159265358979323846;
  static constexpr double CX = WIDTH * 0.5;
  static constexpr double CY = HEIGHT * 0.5;
  static constexpr double DOT_RADIUS = 2.5;
  // 4 * (sqrt(2) - 1) / 3 for cubic Bezier circle approximation.
  static constexpr double KAPPA = 0.5522847498307936;
  static constexpr double EPS = 1e-6;

  std::vector<SVG::Node> root_children;

  auto RayBoxHit = [](double theta) -> std::pair<double, double> {
    const double dx = std::cos(theta);
    const double dy = std::sin(theta);
    double t = 1e30;
    if (dx > EPS) {
      t = std::min(t, (WIDTH - CX) / dx);
    } else if (dx < -EPS) {
      t = std::min(t, (0.0 - CX) / dx);
    }
    if (dy > EPS) {
      t = std::min(t, (HEIGHT - CY) / dy);
    } else if (dy < -EPS) {
      t = std::min(t, (0.0 - CY) / dy);
    }
    return {CX + t * dx, CY + t * dy};
  };

  // Faint non-overlapping wedges showing a fundamental domain for
  // D3, D4, D6, and D12 (each starting on a mirror plane).
  auto AddWedge = [&](int s1, int s2, uint32_t color) {
    CHECK(s1 >= 0 && s1 < s2 && s2 <= SEGMENTS);
    const double theta1 = (2.0 * PI * s1) / SEGMENTS;
    const double theta2 = (2.0 * PI * s2) / SEGMENTS;

    const std::pair<double, double> p1 = RayBoxHit(theta1);
    const std::pair<double, double> p2 = RayBoxHit(theta2);

    SVG::Path path;
    path.data.push_back(SVG::MoveTo{CX, CY});
    path.data.push_back(SVG::LineTo{p1.first, p1.second});

    static constexpr std::array<std::pair<double, double>, 4> CORNERS = {{
      {(double)WIDTH, (double)HEIGHT},
      {0.0, (double)HEIGHT},
      {0.0, 0.0},
      {(double)WIDTH, 0.0},
    }};
    for (const std::pair<double, double> &corner : CORNERS) {
      double angle = std::atan2(corner.second - CY, corner.first - CX);
      if (angle < 0.0) angle += 2.0 * PI;
      if (angle > theta1 + EPS && angle < theta2 - EPS) {
        path.data.push_back(SVG::LineTo{corner.first, corner.second});
      }
    }

    path.data.push_back(SVG::LineTo{p2.first, p2.second});
    path.data.push_back(SVG::ClosePath{});

    SVG::Style wedge_style;
    wedge_style.fill_color = color;
    wedge_style.stroke_color = SVG::COLOR_NONE;

    std::vector<SVG::Node> wedge_nodes;
    wedge_nodes.push_back(SVG::Node{std::move(path)});
    root_children.push_back(
        SVG::MakeGroup(std::move(wedge_style), std::move(wedge_nodes)));
  };

  // D3 (60 deg, top-right): faint pink.
  AddWedge(3 * SEGMENTS / 4, 3 * SEGMENTS / 4 + SEGMENTS / 6, 0xFFE8E8FF);
  // D4 (45 deg, bottom-right): faint yellow.
  AddWedge(0, SEGMENTS / 8, 0xFFF5DCFF);
  // D6 (30 deg, bottom-left): faint green.
  AddWedge(SEGMENTS / 4, SEGMENTS / 4 + SEGMENTS / 12, 0xE8F8E8FF);
  // D12 (15 deg, top-left): faint blue.
  AddWedge(SEGMENTS / 2, SEGMENTS / 2 + SEGMENTS / 24, 0xE8F0FFFF);

  std::vector<SVG::Node> children;
  std::vector<SVG::Node> dense_children;

  auto AddPoint = [&](std::vector<SVG::Node> *out, double x, double y) {
    if (x < -EPS || x > WIDTH + EPS || y < -EPS || y > HEIGHT + EPS) {
      return;
    }

    const double r = DOT_RADIUS;
    const double k = r * KAPPA;
    SVG::Path path;
    path.data = {
      SVG::MoveTo{x + r, y},
      SVG::CubicBezier{x + r, y + k, x + k, y + r, x, y + r},
      SVG::CubicBezier{x - k, y + r, x - r, y + k, x - r, y},
      SVG::CubicBezier{x - r, y - k, x - k, y - r, x, y - r},
      SVG::CubicBezier{x + k, y - r, x + r, y - k, x + r, y},
      SVG::ClosePath{},
    };
    out->push_back(SVG::Node{std::move(path)});
  };

  if (CIRCLES > 0) {
    // Degenerate circle at r = 0.
    AddPoint(&children, CX, CY);
  }

  for (int k = 1; k < CIRCLES; k++) {
    const double radius = k * (CIRCLE_DIAMETER * 0.5);
    for (int s = 0; s < SEGMENTS; s++) {
      const double theta = (2.0 * PI * s) / SEGMENTS;
      const double x = CX + radius * std::cos(theta);
      const double y = CY + radius * std::sin(theta);
      AddPoint(&children, x, y);
    }
  }

  for (int k = DENSE_AFTER_CIRCLE; k + 1 < CIRCLES; k++) {
    const double radius = (k + 0.5) * (CIRCLE_DIAMETER * 0.5);
    for (int s = 0; s < SEGMENTS; s++) {
      const double theta = (2.0 * PI * (s + 0.5)) / SEGMENTS;
      const double x = CX + radius * std::cos(theta);
      const double y = CY + radius * std::sin(theta);
      AddPoint(&dense_children, x, y);
    }
  }

  SVG::Style style;
  style.fill_color = 0xCCCCCCFF;
  style.stroke_color = SVG::COLOR_NONE;
  root_children.push_back(
      SVG::MakeGroup(std::move(style), std::move(children)));

  SVG::Style dense_style;
  dense_style.fill_color = 0xEEEEEEFF;
  dense_style.stroke_color = SVG::COLOR_NONE;
  root_children.push_back(
      SVG::MakeGroup(std::move(dense_style), std::move(dense_children)));

  SVG::Doc doc;
  doc.view_box = std::array<double, 4>{
    0.0, 0.0, (double)WIDTH, (double)HEIGHT,
  };
  doc.root = SVG::MakeGroup(std::nullopt, std::move(root_children));

  CHECK(Util::WriteFile(filename, SVG::ToSVG(doc))) << filename;
}

// Reads the input SVG and discards all of the lines/fills that are
// faint (closer to white than black). Consider only stroked lines.
// For the remaining line segments, snap their endpoints to the
// closest grid points on the template. Drop zero-length segments.
// Induce dihedral symmetry with the given number of planes (must
// be 2, 3, 4, 6, 12): Mirror across each of the mirror planes,
// and apply the rotations to create the orbit. Assume that one
// of the mirror planes is the line passing vertically through
// the center.
//
// Then, join endpoints that are coincident on the same vertex.
// The expectation is that each vertex has two endpoints, forming
// closed loops. Output a new SVG with these paths. Use svg.h
// to parse and textualize the SVGs, and Util::WriteFile to write.
static void NormalizeSnowflake(int planes,
                               std::string_view infile,
                               std::string_view outfile) {
  CHECK(planes > 1 && (12 % planes) == 0) << planes;
  static_assert(SEGMENTS % 4 == 0);
  CHECK(SEGMENTS % planes == 0) << planes;

  static constexpr double PI = 3.14159265358979323846;
  static constexpr double CX = WIDTH * 0.5;
  static constexpr double CY = HEIGHT * 0.5;
  static constexpr double EPS = 1e-6;

  // Polar grid vertex in half-step units: (k2, s2), with (0, 0) for the
  // center. Primary points have even (k2, s2); quad centers have odd
  // (k2, s2).
  using Vertex = std::pair<int, int>;
  using Edge = std::pair<Vertex, Vertex>;
  static constexpr int SEGMENTS2 = 2 * SEGMENTS;

  auto VertexPos = [](const Vertex &v) -> std::pair<double, double> {
    const auto &[k2, s2] = v;
    if (k2 == 0) return {CX, CY};
    const double radius = k2 * (CIRCLE_DIAMETER * 0.25);
    const double theta = (2.0 * PI * s2) / SEGMENTS2;
    return {CX + radius * std::cos(theta), CY + radius * std::sin(theta)};
  };

  struct GridPoint {
    Vertex v;
    double x = 0.0;
    double y = 0.0;
  };

  std::vector<GridPoint> grid_points;
  auto AddGridPoint = [&](const Vertex &v) {
    const auto &[x, y] = VertexPos(v);
    if (x < -EPS || x > WIDTH + EPS || y < -EPS || y > HEIGHT + EPS) {
      return;
    }
    grid_points.push_back(GridPoint{v, x, y});
  };

  if (CIRCLES > 0) {
    grid_points.push_back(GridPoint{{0, 0}, CX, CY});
  }
  for (int k = 1; k < CIRCLES; k++) {
    for (int s = 0; s < SEGMENTS; s++) {
      AddGridPoint({2 * k, 2 * s});
    }
  }
  for (int k = DENSE_AFTER_CIRCLE; k + 1 < CIRCLES; k++) {
    for (int s = 0; s < SEGMENTS; s++) {
      AddGridPoint({2 * k + 1, 2 * s + 1});
    }
  }
  CHECK(!grid_points.empty());

  auto Snap = [&](double x, double y) -> Vertex {
    int best_idx = 0;
    double best_d2 = -1.0;
    for (int i = 0; i < (int)grid_points.size(); i++) {
      const double dx = x - grid_points[i].x;
      const double dy = y - grid_points[i].y;
      const double d2 = dx * dx + dy * dy;
      if (best_d2 < 0.0 || d2 < best_d2) {
        best_d2 = d2;
        best_idx = i;
      }
    }
    return grid_points[best_idx].v;
  };

  auto MakeEdge = [](Vertex a, Vertex b) -> Edge {
    if (b < a) std::swap(a, b);
    return {a, b};
  };

  auto MirrorVert = [](const Vertex &v) -> Vertex {
    const auto &[k2, s2] = v;
    if (k2 == 0) return {0, 0};
    return {k2, (SEGMENTS2 / 2 - s2 + SEGMENTS2) % SEGMENTS2};
  };

  const int step = SEGMENTS2 / planes;
  auto Rotate = [step](const Vertex &v, int r) -> Vertex {
    const auto &[k2, s2] = v;
    if (k2 == 0) return {0, 0};
    return {k2, (s2 + r * step) % SEGMENTS2};
  };

  // True if stroked and closer to black than white (composited over white).
  auto IsDarkStroke = [](const SVG::GraphicsState &st) -> bool {
    if (st.stroke_color == SVG::COLOR_NONE || st.stroke_width <= 0.0) {
      return false;
    }
    const double r = ((st.stroke_color >> 24) & 0xFF) / 255.0;
    const double g = ((st.stroke_color >> 16) & 0xFF) / 255.0;
    const double b = ((st.stroke_color >> 8) & 0xFF) / 255.0;
    double a = ((st.stroke_color & 0xFF) / 255.0) *
               st.stroke_opacity * st.opacity;
    if (a < 0.0) a = 0.0;
    if (a > 1.0) a = 1.0;

    const double er = a * r + (1.0 - a);
    const double eg = a * g + (1.0 - a);
    const double eb = a * b + (1.0 - a);
    return (er + eg + eb) <= 1.5;
  };

  std::optional<std::string> contents = Util::ReadFileOpt(infile);
  CHECK(contents.has_value()) << infile;
  const SVG::Doc in_doc = SVG::ParseOrDie(contents.value());

  // Unique undirected edges after snapping and applying dihedral symmetry.
  std::map<Edge, bool> edges;
  double out_stroke_width = 1.0;
  bool has_stroke_width = false;

  auto AddSegment = [&](double x1, double y1, double x2, double y2) {
    const Vertex v1 = Snap(x1, y1);
    const Vertex v2 = Snap(x2, y2);
    if (v1 == v2) return;

    const Vertex m1 = MirrorVert(v1);
    const Vertex m2 = MirrorVert(v2);
    for (int r = 0; r < planes; r++) {
      edges[MakeEdge(Rotate(v1, r), Rotate(v2, r))] = false;
      edges[MakeEdge(Rotate(m1, r), Rotate(m2, r))] = false;
    }
  };

  std::function<void(const SVG::Node &, const SVG::GraphicsState &)> Visit =
      [&](const SVG::Node &node, const SVG::GraphicsState &state) {
    if (const SVG::G *g = std::get_if<SVG::G>(&node.v)) {
      const SVG::GraphicsState next = SVG::UpdateState(state, g->style);
      for (const SVG::Node &child : g->children) {
        Visit(child, next);
      }
    } else if (const SVG::Path *path = std::get_if<SVG::Path>(&node.v)) {
      if (!IsDarkStroke(state)) return;
      if (!has_stroke_width) {
        out_stroke_width = state.stroke_width;
        has_stroke_width = true;
      }

      double cx = 0.0, cy = 0.0;
      double sx = 0.0, sy = 0.0;
      bool has_pos = false;
      for (const SVG::PathCommand &raw_cmd : path->data) {
        const SVG::PathCommand cmd =
            SVG::TransformCommand(state.transform, raw_cmd);
        if (const auto *m = std::get_if<SVG::MoveTo>(&cmd)) {
          cx = sx = m->x;
          cy = sy = m->y;
          has_pos = true;
        } else if (const auto *l = std::get_if<SVG::LineTo>(&cmd)) {
          if (has_pos) AddSegment(cx, cy, l->x, l->y);
          cx = l->x;
          cy = l->y;
          has_pos = true;
        } else if (const auto *c = std::get_if<SVG::CubicBezier>(&cmd)) {
          if (has_pos) AddSegment(cx, cy, c->x, c->y);
          cx = c->x;
          cy = c->y;
          has_pos = true;
        } else if (std::get_if<SVG::ClosePath>(&cmd) != nullptr) {
          if (has_pos) AddSegment(cx, cy, sx, sy);
          cx = sx;
          cy = sy;
        }
      }
    }
  };

  Visit(in_doc.root, SVG::GraphicsState{});

  std::map<Vertex, std::vector<Vertex>> adj;
  for (const auto &kv : edges) {
    const Edge &e = kv.first;
    adj[e.first].push_back(e.second);
    adj[e.second].push_back(e.first);
  }

  auto UnusedDegree = [&](const Vertex &v) -> int {
    int deg = 0;
    for (const Vertex &nb : adj[v]) {
      if (!edges[MakeEdge(v, nb)]) deg++;
    }
    return deg;
  };

  auto NextUnused = [&](const Vertex &v) -> std::optional<Vertex> {
    for (const Vertex &nb : adj[v]) {
      const Edge e = MakeEdge(v, nb);
      if (!edges[e]) {
        edges[e] = true;
        return nb;
      }
    }
    return std::nullopt;
  };

  std::vector<SVG::Node> out_children;
  auto EmitPath = [&](const std::vector<Vertex> &chain, bool closed) {
    if (chain.size() < 2) return;
    SVG::Path path;
    const auto &[x0, y0] = VertexPos(chain[0]);
    path.data.push_back(SVG::MoveTo{x0, y0});
    for (size_t i = 1; i < chain.size(); i++) {
      const auto &[x, y] = VertexPos(chain[i]);
      path.data.push_back(SVG::LineTo{x, y});
    }
    if (closed) {
      path.data.push_back(SVG::ClosePath{});
    }
    out_children.push_back(SVG::Node{std::move(path)});
  };

  // Trace any open paths first (starting at odd-degree vertices).
  for (const auto &kv : adj) {
    const Vertex &start = kv.first;
    while (UnusedDegree(start) % 2 == 1) {
      std::vector<Vertex> chain;
      chain.push_back(start);
      Vertex cur = start;
      while (std::optional<Vertex> next = NextUnused(cur)) {
        cur = next.value();
        chain.push_back(cur);
      }
      EmitPath(chain, false);
    }
  }

  // Remaining vertices all have even unused degree, forming closed loops.
  for (auto &kv : edges) {
    if (kv.second) continue;
    kv.second = true;
    const Vertex start = kv.first.first;
    std::vector<Vertex> chain;
    chain.push_back(start);
    Vertex cur = kv.first.second;
    while (cur != start) {
      chain.push_back(cur);
      std::optional<Vertex> next = NextUnused(cur);
      CHECK(next.has_value());
      cur = next.value();
    }
    EmitPath(chain, true);
  }

  SVG::Style style;
  style.fill_color = SVG::COLOR_NONE;
  style.stroke_color = 0x000000FF;
  style.stroke_width = out_stroke_width;

  SVG::Doc out_doc;
  out_doc.view_box = std::array<double, 4>{
    0.0, 0.0, (double)WIDTH, (double)HEIGHT,
  };
  out_doc.root = SVG::MakeGroup(std::move(style), std::move(out_children));

  CHECK(Util::WriteFile(outfile, SVG::ToSVG(out_doc))) << outfile;
}

int main(int argc, char **argv) {
  ANSI::Init();

  CHECK(argc == 3 || argc == 4) << "./snowflake.exe n snow.svg [out.svg]";

  int n = atoi(argv[1]);
  CHECK(n > 1 && (12 % n) == 0);

  std::string_view infile = argv[2];
  std::string_view outfile = argc == 4 ? argv[3] : infile;

  // MakeTemplateSVG("template.svg");

  NormalizeSnowflake(n, infile, outfile);

  return 0;
}
