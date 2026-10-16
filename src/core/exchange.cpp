#include "exchange.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>

#include "miniz.h"

namespace facet {

std::string numText(double v, int digits) {
  char b[40];
  std::snprintf(b, sizeof b, "%.*g", digits, v);
  for (char* c = b; *c; c++) if (*c == ',') *c = '.';  // a locale's decimal comma (%g never groups thousands)
  return b;
}

bool parseNum(const char* s, const char* end, double& out) {
  while (s < end && (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\r')) s++;
  bool neg = false;
  if (s < end && (*s == '-' || *s == '+')) neg = *s++ == '-';
  double mant = 0;
  int digits = 0, scale = 0;
  for (; s < end && *s >= '0' && *s <= '9'; s++, digits++) mant = mant * 10 + (*s - '0');
  if (s < end && *s == '.')
    for (s++; s < end && *s >= '0' && *s <= '9'; s++, digits++, scale--) mant = mant * 10 + (*s - '0');
  if (!digits) return false;
  if (s < end && (*s == 'e' || *s == 'E')) {
    s++;
    bool eneg = false;
    if (s < end && (*s == '-' || *s == '+')) eneg = *s++ == '-';
    int e = 0, ed = 0;
    for (; s < end && *s >= '0' && *s <= '9'; s++, ed++) e = std::min(e * 10 + (*s - '0'), 9999);
    if (!ed) return false;
    scale += eneg ? -e : e;
  }
  while (s < end && (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\r')) s++;
  if (s != end) return false;
  out = (neg ? -mant : mant) * std::pow(10.0, scale);
  return std::isfinite(out);
}

namespace {

std::string escape(const std::string& s) {
  std::string o;
  for (char c : s) {
    switch (c) {
      case '&': o += "&amp;"; break;
      case '<': o += "&lt;"; break;
      case '>': o += "&gt;"; break;
      case '"': o += "&quot;"; break;
      case '\'': o += "&apos;"; break;
      default: o += c;
    }
  }
  return o;
}

const char* kContentTypes =
    "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
    "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">"
    "<Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
    "<Default Extension=\"model\" ContentType=\"application/vnd.ms-package.3dmanufacturing-3dmodel+xml\"/>"
    "</Types>\n";
const char* kRels =
    "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
    "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
    "<Relationship Target=\"/3D/3dmodel.model\" Id=\"rel0\" Type=\"http://schemas.microsoft.com/3dmanufacturing/2013/01/3dmodel\"/>"
    "</Relationships>\n";

// ---- a small XML tag scanner: enough for 3MF (elements, attributes; comments, PIs and CDATA skipped) ----
struct Tag {
  std::string name;  // local name (namespace prefix dropped)
  bool closing = false, selfClosing = false;
  std::vector<std::pair<std::string, std::string>> attrs;  // local names
  const std::string* attr(const char* k) const {
    for (auto& [n, v] : attrs) if (n == k) return &v;
    return nullptr;
  }
};
std::string local(const std::string& qname) {
  const size_t c = qname.find(':');
  return c == std::string::npos ? qname : qname.substr(c + 1);
}
/** Calls f for each tag; stops (returns false) if f does. */
bool scan(const std::string& x, const std::function<bool(const Tag&)>& f) {
  size_t i = 0;
  const size_t n = x.size();
  Tag t;
  while (true) {
    i = x.find('<', i);
    if (i == std::string::npos) return true;
    if (x.compare(i, 4, "<!--") == 0) { i = x.find("-->", i); if (i == std::string::npos) return true; continue; }
    if (x.compare(i, 9, "<![CDATA[") == 0) { i = x.find("]]>", i); if (i == std::string::npos) return true; continue; }
    if (i + 1 < n && (x[i + 1] == '?' || x[i + 1] == '!')) { i = x.find('>', i); if (i == std::string::npos) return true; continue; }
    size_t j = i + 1;
    t.closing = j < n && x[j] == '/';
    if (t.closing) j++;
    size_t s = j;
    while (j < n && !std::strchr(" \t\r\n/>", x[j])) j++;
    t.name = local(x.substr(s, j - s));
    t.attrs.clear();
    t.selfClosing = false;
    while (j < n) {
      while (j < n && std::strchr(" \t\r\n", x[j])) j++;
      if (j >= n) return true;
      if (x[j] == '>') { j++; break; }
      if (x[j] == '/') { t.selfClosing = true; j++; continue; }
      s = j;
      while (j < n && !std::strchr(" \t\r\n=/>", x[j])) j++;
      std::string key = local(x.substr(s, j - s));
      while (j < n && std::strchr(" \t\r\n", x[j])) j++;
      if (j < n && x[j] == '=') {
        j++;
        while (j < n && std::strchr(" \t\r\n", x[j])) j++;
        if (j < n && (x[j] == '"' || x[j] == '\'')) {
          const char q = x[j++];
          s = j;
          j = x.find(q, j);
          if (j == std::string::npos) return true;
          t.attrs.push_back({key, x.substr(s, j - s)});
          j++;
        }
      } else if (key.empty()) {
        j++;  // stray character
      }
    }
    i = j;
    if (!f(t)) return false;
  }
}

bool num(const Tag& t, const char* k, double& v) {
  const std::string* s = t.attr(k);
  return s && parseNum(s->data(), s->data() + s->size(), v);
}

struct Affine {  // 3MF row-major 4x3: p' = [x y z 1] · M
  double m[12] = {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0};
  V3 apply(V3 p) const {
    return {p.x * m[0] + p.y * m[3] + p.z * m[6] + m[9], p.x * m[1] + p.y * m[4] + p.z * m[7] + m[10], p.x * m[2] + p.y * m[5] + p.z * m[8] + m[11]};
  }
  Affine then(const Affine& o) const {  // this, then o
    Affine r;
    for (int row = 0; row < 4; row++)
      for (int c = 0; c < 3; c++) {
        double v = row == 3 ? o.m[9 + c] : 0;
        for (int k = 0; k < 3; k++) v += m[row * 3 + k] * o.m[k * 3 + c];
        r.m[row * 3 + c] = v;
      }
    return r;
  }
  double det() const { return m[0] * (m[4] * m[8] - m[5] * m[7]) - m[1] * (m[3] * m[8] - m[5] * m[6]) + m[2] * (m[3] * m[7] - m[4] * m[6]); }
};
bool parseTransform(const std::string* s, Affine& a) {
  if (!s) return true;
  const char* p = s->data();
  const char* end = p + s->size();
  for (int k = 0; k < 12; k++) {
    while (p < end && std::strchr(" \t\r\n", *p)) p++;
    const char* q = p;
    while (q < end && !std::strchr(" \t\r\n", *q)) q++;
    if (!parseNum(p, q, a.m[k])) return false;
    p = q;
  }
  return true;
}

}  // namespace

std::string write3mf(const std::vector<ExportObject>& objects, double scale) {
  std::string model;
  size_t estimate = 600;
  for (auto& o : objects) estimate += o.mesh.pos.size() * 14 + o.mesh.tri.size() * 9 + 200;
  model.reserve(estimate);
  model += "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
           "<model unit=\"millimeter\" xml:lang=\"en-US\" xmlns=\"http://schemas.microsoft.com/3dmanufacturing/core/2015/02\">\n"
           " <metadata name=\"Application\">Facet</metadata>\n <resources>\n  <basematerials id=\"1\">\n";
  for (auto& o : objects) {
    char c[16];
    std::snprintf(c, sizeof c, "#%06X", unsigned(o.color & 0xFFFFFF));
    model += "   <base name=\"" + escape(o.material.empty() ? o.name : o.material) + "\" displaycolor=\"" + c + "\"/>\n";
  }
  model += "  </basematerials>\n";
  for (size_t i = 0; i < objects.size(); i++) {
    const Mesh& m = objects[i].mesh;
    model += "  <object id=\"" + std::to_string(i + 2) + "\" type=\"model\" name=\"" + escape(objects[i].name) + "\" pid=\"1\" pindex=\"" + std::to_string(i) +
             "\">\n   <mesh>\n    <vertices>\n";
    for (size_t v = 0; v + 2 < m.pos.size(); v += 3)
      model += "     <vertex x=\"" + numText(m.pos[v] * scale, 8) + "\" y=\"" + numText(m.pos[v + 1] * scale, 8) + "\" z=\"" + numText(m.pos[v + 2] * scale, 8) + "\"/>\n";
    model += "    </vertices>\n    <triangles>\n";
    for (size_t t = 0; t + 2 < m.tri.size(); t += 3)
      model += "     <triangle v1=\"" + std::to_string(m.tri[t]) + "\" v2=\"" + std::to_string(m.tri[t + 1]) + "\" v3=\"" + std::to_string(m.tri[t + 2]) + "\"/>\n";
    model += "    </triangles>\n   </mesh>\n  </object>\n";
  }
  model += " </resources>\n <build>\n";
  for (size_t i = 0; i < objects.size(); i++) model += "  <item objectid=\"" + std::to_string(i + 2) + "\"/>\n";
  model += " </build>\n</model>\n";

  mz_zip_archive zip{};
  std::string out;
  if (!mz_zip_writer_init_heap(&zip, 0, model.size() / 4 + 4096)) return out;
  const bool ok = mz_zip_writer_add_mem(&zip, "[Content_Types].xml", kContentTypes, std::strlen(kContentTypes), MZ_DEFAULT_LEVEL) &&
                  mz_zip_writer_add_mem(&zip, "_rels/.rels", kRels, std::strlen(kRels), MZ_DEFAULT_LEVEL) &&
                  mz_zip_writer_add_mem(&zip, "3D/3dmodel.model", model.data(), model.size(), MZ_DEFAULT_LEVEL);
  void* buf = nullptr;
  size_t size = 0;
  if (ok && mz_zip_writer_finalize_heap_archive(&zip, &buf, &size)) out.assign(static_cast<const char*>(buf), size);
  if (buf) mz_free(buf);
  mz_zip_writer_end(&zip);
  return out;
}

Mesh read3mf(const std::string& package, std::string& err, size_t maxXmlBytes, size_t maxTris) {
  Mesh out;
  mz_zip_archive zip{};
  if (!mz_zip_reader_init_mem(&zip, package.data(), package.size(), 0)) { err = "not a 3MF file (not a zip package)"; return out; }
  struct Sink { std::string data; size_t cap; bool over = false; };
  auto extract = [&](const char* name, std::string& into) {
    const int idx = mz_zip_reader_locate_file(&zip, name, nullptr, 0);
    if (idx < 0) return false;
    Sink sink{{}, maxXmlBytes};
    // streamed with a hard cap: a zip's own size fields are not trusted
    auto write = [](void* opaque, mz_uint64, const void* p, size_t n) -> size_t {
      auto* s = static_cast<Sink*>(opaque);
      if (s->data.size() + n > s->cap) { s->over = true; return 0; }
      s->data.append(static_cast<const char*>(p), n);
      return n;
    };
    const bool ok = mz_zip_reader_extract_to_callback(&zip, mz_uint(idx), write, &sink, 0);
    if (sink.over) { err = "the 3MF model is larger than " + std::to_string(maxXmlBytes >> 20) + " MB when unpacked"; return false; }
    if (!ok) { err = "the 3MF package is damaged"; return false; }
    into = std::move(sink.data);
    return true;
  };
  // the model part: named by the package relationships, else the usual place
  std::string rels, modelName = "3D/3dmodel.model", xml;
  if (extract("_rels/.rels", rels))
    scan(rels, [&](const Tag& t) {
      const std::string* type = t.attr("Type");
      const std::string* target = t.attr("Target");
      if (t.name == "Relationship" && type && target && type->find("3dmodel") != std::string::npos) {
        modelName = *target;
        if (!modelName.empty() && modelName[0] == '/') modelName.erase(0, 1);
        return false;
      }
      return true;
    });
  err.clear();
  const bool found = extract(modelName.c_str(), xml);
  mz_zip_reader_end(&zip);
  if (!found) { if (err.empty()) err = "the 3MF package has no 3D model"; return out; }

  // objects: their own mesh and the components that place other objects inside them
  struct Component { int object; Affine at; };
  struct Object { std::vector<float> pos; std::vector<uint32_t> tri; std::vector<Component> parts; };
  std::map<int, Object> objects;
  std::vector<std::pair<int, Affine>> build;
  Object* cur = nullptr;
  bool inBuild = false, inMesh = false;
  double unit = 1;
  size_t tris = 0;
  std::string why;
  scan(xml, [&](const Tag& t) {
    if (t.name == "model" && !t.closing) {
      if (const std::string* u = t.attr("unit")) {
        static const std::map<std::string, double> units = {{"micron", 0.001}, {"millimeter", 1}, {"centimeter", 10}, {"inch", 25.4}, {"foot", 304.8}, {"meter", 1000}};
        auto it = units.find(*u);
        if (it == units.end()) { why = "unknown unit \"" + *u + "\""; return false; }
        unit = it->second;
      }
    } else if (t.name == "object") {
      if (t.closing || t.selfClosing) { cur = nullptr; return true; }
      double id;
      if (!num(t, "id", id)) { why = "an object without an id"; return false; }
      cur = &objects[int(id)];
    } else if (t.name == "mesh") {
      inMesh = !t.closing && !t.selfClosing;
    } else if (t.name == "vertex" && cur && inMesh) {
      double x, y, z;
      if (!num(t, "x", x) || !num(t, "y", y) || !num(t, "z", z)) { why = "a vertex with a missing or invalid coordinate"; return false; }
      cur->pos.insert(cur->pos.end(), {float(x * unit), float(y * unit), float(z * unit)});
    } else if (t.name == "triangle" && cur && inMesh) {
      double a, b, c;
      if (!num(t, "v1", a) || !num(t, "v2", b) || !num(t, "v3", c) || a < 0 || b < 0 || c < 0) { why = "a triangle with an invalid corner"; return false; }
      if (++tris > maxTris) { why = "more than " + std::to_string(maxTris / 1000000) + " million triangles"; return false; }
      cur->tri.insert(cur->tri.end(), {uint32_t(a), uint32_t(b), uint32_t(c)});
    } else if (t.name == "component" && cur) {
      double id;
      Affine at;
      if (t.attr("path")) { why = "it uses the 3MF Production extension (models in several files), which Facet does not read"; return false; }
      if (!num(t, "objectid", id) || !parseTransform(t.attr("transform"), at)) { why = "a component with an invalid reference or transform"; return false; }
      cur->parts.push_back({int(id), at});
    } else if (t.name == "build") {
      inBuild = !t.closing && !t.selfClosing;
    } else if (t.name == "item" && inBuild) {
      double id;
      Affine at;
      if (!num(t, "objectid", id) || !parseTransform(t.attr("transform"), at)) { why = "a build item with an invalid reference or transform"; return false; }
      build.push_back({int(id), at});
    }
    return true;
  });
  if (!why.empty()) { err = why; return out; }
  // place every built object (through its components, at most 16 levels deep)
  std::function<bool(int, const Affine&, int)> place = [&](int id, const Affine& at, int depth) {
    if (depth > 16) { why = "components nested too deep (or in a loop)"; return false; }
    auto it = objects.find(id);
    if (it == objects.end()) { why = "a reference to an object that is not in the file"; return false; }
    const Object& o = it->second;
    const uint32_t base = uint32_t(out.pos.size() / 3), nv = uint32_t(o.pos.size() / 3);
    const bool flip = at.det() < 0;  // a mirroring transform turns the faces inside out
    for (size_t v = 0; v + 2 < o.pos.size(); v += 3) {
      const V3 p = at.apply({o.pos[v], o.pos[v + 1], o.pos[v + 2]});
      out.pos.insert(out.pos.end(), {float(p.x), float(p.y), float(p.z)});
    }
    for (size_t t = 0; t + 2 < o.tri.size(); t += 3) {
      if (o.tri[t] >= nv || o.tri[t + 1] >= nv || o.tri[t + 2] >= nv) { why = "a triangle refers to a vertex that does not exist"; return false; }
      out.tri.insert(out.tri.end(), {base + o.tri[t], base + (flip ? o.tri[t + 2] : o.tri[t + 1]), base + (flip ? o.tri[t + 1] : o.tri[t + 2])});
      if (out.tri.size() > 3 * maxTris) { why = "more than " + std::to_string(maxTris / 1000000) + " million triangles once placed"; return false; }
    }
    for (auto& c : o.parts)
      if (!place(c.object, c.at.then(at), depth + 1)) return false;
    return true;
  };
  for (auto& [id, at] : build)
    if (!place(id, at, 0)) { err = why; return Mesh{}; }
  for (float c : out.pos)
    if (!std::isfinite(c)) { err = "the file contains invalid coordinates"; return Mesh{}; }
  if (out.tri.empty()) err = "the 3MF file has no triangles to import";
  return out;
}

}  // namespace facet
