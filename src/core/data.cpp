#include "data.h"

#include <cmath>
#include <stdexcept>

namespace facet {

template <class T>
static const T& find(const std::vector<std::pair<std::string, T>>& v, const std::string& k) {
  for (auto& [key, val] : v) if (key == k) return val;
  return v.front().second;  // unknown key → first entry (keeps old files loadable)
}

// Sources: US formula d = 0.8128 s + 11.63; BS 6820 (UK: C = 40 mm at "C", 1.25 mm per letter);
// ISO 8653 (size = circumference); DE (size = diameter); CH/IT/ES (C − 40).
// India / Japan / China have no published formula: consensus jeweller charts (India ≈ C − 40,
// Japan ≈ 13 mm Ø at size 1, +0.333 mm per size). Verify against the client's own gauge for these;
// their labels say "approx." so the UI and tech reports don't present them as exact.
const std::vector<std::pair<std::string, SizeSystem>>& sizeSystems() {
  static const std::vector<std::pair<std::string, SizeSystem>> v = [] {
    auto dia = [](double d) { return PI * d; };
    auto ukFmt = [](double s) {
      int i = int(std::floor(s));
      std::string half = (s - i) >= 0.5 ? "½" : "";
      return (i < 26 ? std::string(1, char('A' + i)) : "Z+" + std::to_string(i - 25)) + half;
    };
    std::vector<std::pair<std::string, SizeSystem>> s = {
        {"us", {"US / Canada", [=](double x) { return dia(0.8128 * x + 11.63); }, [](double c) { return (c / PI - 11.63) / 0.8128; }, 0, 16, 0.25, {}}},
        {"dmm", {"Inner diameter / ID (mm)", dia, [](double c) { return c / PI; }, 10, 30, 0.05, {}}},
        {"uk", {"UK / Australia", [](double x) { return 37.5 + 1.25 * x; }, [](double c) { return (c - 37.5) / 1.25; }, 0, 33, 0.5, ukFmt}},
        {"eu", {"EU / ISO / France", [](double x) { return x; }, [](double c) { return c; }, 38, 80, 0.5, {}}},
        {"de", {"Germany (Ø mm)", dia, [](double c) { return c / PI; }, 12, 25.5, 0.25, {}}},
        {"ch", {"Swiss / Italy / Spain", [](double x) { return x + 40; }, [](double c) { return c - 40; }, 0, 40, 0.5, {}}},
        {"in", {"India (approx.)", [](double x) { return x + 40; }, [](double c) { return c - 40; }, 1, 36, 0.5, {}}},
        {"jp", {"Japan (approx.)", [=](double x) { return dia(12.67 + 0.333 * x); }, [](double c) { return (c / PI - 12.67) / 0.333; }, 1, 36, 0.5, {}}},
        {"cn", {"China / Hong Kong (approx.)", [=](double x) { return dia(12.67 + 0.333 * x); }, [](double c) { return (c / PI - 12.67) / 0.333; }, 1, 36, 0.5, {}}},
        {"cmm", {"Circumference (mm)", [](double x) { return x; }, [](double c) { return c; }, 32, 95, 0.1, {}}},
        {"din", {"Diameter (inch)", [=](double x) { return dia(x * 25.4); }, [](double c) { return c / PI / 25.4; }, 0.4, 1.2, 0.005, {}}},
        {"cin", {"Circumference (inch)", [](double x) { return x * 25.4; }, [](double c) { return c / 25.4; }, 1.3, 3.7, 0.01, {}}},
    };
    return s;
  }();
  return v;
}
const SizeSystem& sizeSystem(const std::string& k) { return find(sizeSystems(), k); }
double convertSize(double s, const std::string& from, const std::string& to) {
  const SizeSystem& t = sizeSystem(to);
  double v = t.fromCirc(sizeSystem(from).toCirc(s));
  return std::fmin(t.max, std::fmax(t.min, std::round(v / t.step) * t.step));
}

const std::vector<std::pair<std::string, Metal>>& metals() {
  static const std::vector<std::pair<std::string, Metal>> v = {
      {"au18y", {"18K Yellow", 15.5, 0xe8c068}}, {"au18w", {"18K White", 15.9, 0xdcdcd8}}, {"au18r", {"18K Rose", 15.1, 0xe7a98b}},
      {"au22", {"22K Gold", 17.8, 0xf0bf55}},    {"au24", {"24K Gold", 19.32, 0xf2c14e}},  {"au14y", {"14K Yellow", 13.1, 0xe5c177}},
      {"au14w", {"14K White", 12.6, 0xd9d9d4}},  {"au14r", {"14K Rose", 13.0, 0xe6ad90}},  {"au10y", {"10K Yellow", 11.6, 0xdfc07f}},
      {"au9y", {"9K Yellow", 11.2, 0xdcc085}},   {"pt950", {"Platinum 950", 20.1, 0xd5d7da}}, {"pd950", {"Palladium 950", 11.0, 0xcfd0d0}},
      {"ag925", {"Silver 925", 10.36, 0xe4e6e8}}, {"wax", {"Casting wax", 1.0, 0x3d8b5a}},
  };
  return v;
}
const std::vector<std::pair<std::string, Stone>>& stones() {
  static const std::vector<std::pair<std::string, Stone>> v = {
      {"diamond", {"Diamond", 3.52, 2.417, 0.044, 0xffffff}},   {"labdiamond", {"Lab diamond", 3.52, 2.417, 0.044, 0xffffff}},
      {"moissanite", {"Moissanite", 3.21, 2.65, 0.104, 0xffffff}}, {"cz", {"Cubic zirconia", 5.7, 2.15, 0.06, 0xffffff}},
      {"ruby", {"Ruby", 4.0, 1.77, 0.018, 0xd0103a}},           {"sapphire", {"Blue sapphire", 4.0, 1.77, 0.018, 0x1f4fbf}},
      {"emerald", {"Emerald", 2.72, 1.58, 0.014, 0x1f9e5a}},    {"amethyst", {"Amethyst", 2.65, 1.55, 0.013, 0x8a4fc4}},
      {"topaz", {"Blue topaz", 3.53, 1.62, 0.014, 0x5fb6e0}},   {"pearl", {"Pearl", 2.71, 1.53, 0, 0xf3ece2}},
  };
  return v;
}
const Metal& metal(const std::string& k) { return find(metals(), k); }
const Stone& stone(const std::string& k) { return find(stones(), k); }

// ---------- profiles ----------
static std::vector<V2> arc(double cx, double cy, double rx, double ry, double a0, double a1, int n, int from, int to) {
  std::vector<V2> p;
  for (int i = from; i <= to; i++) { double a = a0 + (a1 - a0) * i / n; p.push_back({cx + rx * std::cos(a), cy + ry * std::sin(a)}); }
  return p;
}
/** bottom edge (0,0)→(0.5,·) following f, then `top` (right→left), then mirrored bottom edge back. */
static std::vector<V2> makeProfile(std::function<double(double)> bottom, std::vector<V2> top) {
  std::vector<V2> p;
  const int n = 8;
  for (int i = 0; i <= n; i++) { double x = 0.5 * i / n; p.push_back({x, bottom(x)}); }
  p.insert(p.end(), top.begin(), top.end());
  for (int i = n; i > 0; i--) { double x = -0.5 * i / n; p.push_back({x, bottom(-x)}); }
  return p;
}
const std::vector<std::pair<std::string, Profile>>& profiles() {
  static const std::vector<std::pair<std::string, Profile>> v = [] {
    auto flat = [](double) { return 0.0; };
    std::vector<std::pair<std::string, Profile>> p = {
        {"comfort", {"Comfort fit", makeProfile([](double x) { return 0.6 * x * x; }, arc(0, 0.15, 0.5, 0.85, 0, PI, 20, 1, 19))}},
        {"dshape", {"D shape", makeProfile(flat, arc(0, 0, 0.5, 1, 0, PI, 20, 1, 19))}},
        {"flat", {"Flat", makeProfile(flat, {{0.5, 0.94}, {0.47, 1}, {-0.47, 1}, {-0.5, 0.94}})}},
        {"square", {"Square", makeProfile(flat, {{0.5, 1}, {-0.5, 1}})}},
        {"euro", {"Euro (flat sides, domed)", makeProfile(flat, [] { auto t = arc(0, 0.6, 0.5, 0.4, 0, PI, 16, 1, 15); t.insert(t.begin(), {0.5, 0.6}); t.push_back({-0.5, 0.6}); return t; }())}},
        {"knife", {"Knife edge", makeProfile(flat, {{0.5, 0.3}, {0.03, 1}, {-0.03, 1}, {-0.5, 0.3}})}},
        {"bevel", {"Bevelled", makeProfile(flat, {{0.5, 0.6}, {0.3, 1}, {-0.3, 1}, {-0.5, 0.6}})}},
        {"concave", {"Concave top", makeProfile(flat, [] { auto t = arc(0, 1.3, 0.5, 0.45, -0.2 * PI, -0.8 * PI, 12, 1, 11); t.insert(t.begin(), {0.5, 1}); t.push_back({-0.5, 1}); return t; }())}},
        {"round", {"Round wire", makeProfile([](double x) { return 0.5 - std::sqrt(std::fmax(0, 0.25 - x * x)); }, arc(0, 0.5, 0.5, 0.5, 0, PI, 20, 1, 19))}},
    };
    return p;
  }();
  return v;
}
const Profile& profile(const std::string& k) { return find(profiles(), k); }

// ---------- gem shapes (default proportions from common trade practice) ----------
const std::vector<std::pair<std::string, GemShape>>& gemShapes() {
  static const std::vector<std::pair<std::string, GemShape>> v = [] {
    auto sq = [](std::vector<double> s) { std::vector<std::pair<double, double>> o; for (double d : s) o.push_back({d, d}); return o; };
    return std::vector<std::pair<std::string, GemShape>>{
        {"round", {"Round", false, 61.5, 1, sq({0.8, 1, 1.1, 1.2, 1.3, 1.5, 1.7, 2, 2.5, 3, 3.5, 4, 4.5, 5, 5.5, 6, 6.5, 7, 7.5, 8, 8.5, 9, 10, 11, 12})}},
        {"oval", {"Oval", false, 60, 1.4, {{5, 3}, {6, 4}, {7, 5}, {8, 6}, {8.5, 6.5}, {9, 7}, {10, 8}, {12, 10}, {14, 10}}}},
        {"cushion", {"Cushion", false, 64, 1, sq({3, 4, 5, 5.5, 6, 6.5, 7, 7.5, 8, 9, 10})}},
        {"princess", {"Princess", false, 70, 1, sq({1.5, 2, 2.5, 3, 3.5, 4, 4.5, 5, 5.5, 6, 6.5, 7})}},
        {"radiant", {"Radiant", false, 66, 1.3, {{5, 4}, {6, 4.5}, {7, 5}, {8, 6}, {9, 7}, {10, 8}}}},
        {"pear", {"Pear", false, 60, 1.5, {{5, 3}, {6, 4}, {7, 5}, {8, 5}, {9, 6}, {10, 7}, {12, 8}}}},
        {"marquise", {"Marquise", false, 59, 2, {{4, 2}, {5, 2.5}, {6, 3}, {8, 4}, {10, 5}, {12, 6}}}},
        {"heart", {"Heart", false, 60, 1, sq({4, 5, 6, 7, 8, 9, 10})}},
        {"trillion", {"Trillion", false, 45, 1, sq({4, 5, 6, 7, 8, 9, 10})}},
        {"emerald", {"Emerald", true, 64, 1.4, {{5, 3}, {6, 4}, {7, 5}, {8, 6}, {9, 7}, {10, 8}, {12, 10}}}},
        {"asscher", {"Asscher", true, 66, 1, sq({4, 5, 5.5, 6, 6.5, 7, 8})}},
        {"baguette", {"Baguette", true, 60, 2, {{2, 1}, {3, 1.5}, {4, 2}, {5, 2.5}, {6, 3}}}},
        {"taperedBaguette", {"Tapered baguette", true, 60, 2, {{3, 1.5}, {4, 2}, {5, 2.5}, {6, 3}, {7, 3.5}}}},
        {"octagon", {"Octagon", true, 64, 1, sq({4, 5, 6, 7, 8, 10})}},
        {"hexagon", {"Hexagon", true, 62, 1.15, {{4.6, 4}, {5.75, 5}, {6.9, 6}, {8, 7}}}},
        {"halfmoon", {"Half moon", true, 55, 0.5, {{3, 6}, {4, 8}, {5, 10}}}},
        {"triangle", {"Triangle", true, 50, 1, sq({4, 5, 6, 7, 8})}},
        {"kite", {"Kite", true, 58, 1.4, {{6, 4}, {8, 5}, {10, 7}}}},
        {"shield", {"Shield", true, 58, 1.1, {{5, 4.5}, {6, 5.5}, {8, 7}}}},
        {"bullet", {"Bullet", true, 58, 1.5, {{4, 2.5}, {6, 4}, {8, 5}}}},
        {"coffin", {"Coffin", true, 60, 1.4, {{6, 4}, {8, 5.5}, {10, 7}}}},
        {"lozenge", {"Lozenge", true, 58, 1.8, {{6, 3}, {8, 4.5}, {10, 5.5}}}},
        {"trapezoid", {"Trapezoid", true, 55, 0.7, {{3, 4.5}, {4, 6}, {5, 7}}}},
        {"pentagon", {"Pentagon", true, 60, 1, sq({4, 5, 6, 7, 8})}},
        {"epaulette", {"Epaulette", true, 58, 1.3, {{5, 4}, {6.5, 5}, {8, 6}}}},
        {"star", {"Star", false, 45, 1, sq({5, 6, 8, 10})}},
        {"flower", {"Flower", false, 50, 1, sq({5, 6, 8, 10})}},
    };
  }();
  return v;
}
const GemShape& gemShape(const std::string& k) { return find(gemShapes(), k); }

}  // namespace facet
