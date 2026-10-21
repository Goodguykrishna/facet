// Rhino .3dm via McNeel's openNURBS (MIT): what MatrixGold / Rhino users open. Facet keeps meshes, so the file holds
// meshes on named layers, in millimetres. Isolated in its own file: openNURBS pulls in <windows.h> on Windows.
#include "exchange.h"

#if defined(FACET_HAVE_OPENNURBS)
#include "opennurbs_public.h"

#include <map>
#include <mutex>

namespace facet {

static void onBegin() {
  static std::once_flag once;
  std::call_once(once, [] { ON::Begin(); });
}

static ON_wString wide(const std::string& utf8) { return ON_wString(utf8.c_str()); }

std::string write3dm(const std::vector<ExportObject>& objects, double scale, std::string& err) {
  onBegin();
  ONX_Model model;
  model.m_properties.m_Application.m_application_name = L"Facet";
  model.m_settings.m_ModelUnitsAndTolerances.m_unit_system = ON_UnitSystem(ON::LengthUnitSystem::Millimeters);
  model.m_settings.m_ModelUnitsAndTolerances.m_absolute_tolerance = 0.001;
  std::map<std::string, int> layers;
  for (const ExportObject& o : objects) {
    if (o.mesh.tri.empty()) continue;
    const std::string layerName = o.name.find("stones") != std::string::npos ? "Gems" : "Metal";
    if (!layers.count(layerName)) {
      const ON_Color c((o.color >> 16) & 255, (o.color >> 8) & 255, o.color & 255);
      layers[layerName] = model.AddLayer(wide(layerName), c);
    }
    auto* mesh = new ON_Mesh(int(o.mesh.tri.size() / 3), int(o.mesh.pos.size() / 3), false, false);
    for (size_t i = 0; i + 2 < o.mesh.pos.size(); i += 3)
      mesh->SetVertex(int(i / 3), ON_3dPoint(o.mesh.pos[i] * scale, o.mesh.pos[i + 1] * scale, o.mesh.pos[i + 2] * scale));
    for (size_t t = 0; t + 2 < o.mesh.tri.size(); t += 3)
      mesh->SetTriangle(int(t / 3), int(o.mesh.tri[t]), int(o.mesh.tri[t + 1]), int(o.mesh.tri[t + 2]));
    // slivers whose corners round to the same float point make openNURBS call the whole mesh invalid; Rhino drops them too
    mesh->CullDegenerateFaces();
    mesh->CullUnusedVertices();
    mesh->ComputeVertexNormals();
    if (!mesh->IsValid()) { delete mesh; err = "a mesh for \"" + o.name + "\" is not valid"; return {}; }
    auto* attr = new ON_3dmObjectAttributes();
    attr->m_layer_index = layers[layerName];
    attr->SetName(wide(o.name), true);
    if (model.AddManagedModelGeometryComponent(mesh, attr).IsEmpty()) { err = "could not add \"" + o.name + "\""; return {}; }
  }
  if (layers.empty()) { err = "nothing to export"; return {}; }
  ON_Write3dmBufferArchive archive(0, false, 0, 0);
  if (!model.Write(archive, 0, nullptr)) { err = "openNURBS could not write the model"; return {}; }
  return std::string(static_cast<const char*>(archive.Buffer()), archive.SizeOfArchive());
}

Mesh read3dm(const std::string& data, std::string& err, size_t maxTris) {
  onBegin();
  ON_Read3dmBufferArchive archive(data.size(), data.data(), false, 0, 0);
  ONX_Model model;
  if (!model.Read(archive, nullptr)) { err = "not a readable .3dm file"; return {}; }
  std::vector<Mesh> parts;
  size_t tris = 0;
  ONX_ModelComponentIterator it(model, ON_ModelComponent::Type::ModelGeometry);
  for (const ON_ModelComponent* mc = it.FirstComponent(); mc; mc = it.NextComponent()) {
    const auto* g = ON_ModelGeometryComponent::Cast(mc);
    const ON_Mesh* m = g ? ON_Mesh::Cast(g->Geometry(nullptr)) : nullptr;
    if (!m) continue;  // breps and curves: Facet reads meshes only (Rhino: Mesh ▸ From NURBS before exporting)
    Mesh out;
    for (int i = 0; i < m->VertexCount(); i++) {
      const ON_3fPoint& p = m->m_V[i];
      out.pos.insert(out.pos.end(), {p.x, p.y, p.z});
    }
    for (int f = 0; f < m->FaceCount(); f++) {
      const ON_MeshFace& fc = m->m_F[f];
      out.tri.insert(out.tri.end(), {uint32_t(fc.vi[0]), uint32_t(fc.vi[1]), uint32_t(fc.vi[2])});
      if (fc.IsQuad()) out.tri.insert(out.tri.end(), {uint32_t(fc.vi[0]), uint32_t(fc.vi[2]), uint32_t(fc.vi[3])});
    }
    tris += out.tri.size() / 3;
    if (tris > maxTris) { err = "too many triangles"; return {}; }
    parts.push_back(std::move(out));
  }
  if (parts.empty()) { err = "no meshes in the file (Rhino: convert surfaces with Mesh ▸ From NURBS first)"; return {}; }
  return concat(parts);
}

}  // namespace facet

#else

namespace facet {
std::string write3dm(const std::vector<ExportObject>&, double, std::string& err) { err = "this build has no .3dm support"; return {}; }
Mesh read3dm(const std::string&, std::string& err, size_t) { err = "this build has no .3dm support"; return {}; }
}  // namespace facet

#endif
