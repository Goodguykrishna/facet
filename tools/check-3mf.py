# Checks a 3MF that Facet wrote against lib3mf, the 3MF Consortium's reference library, in strict mode: no warnings,
# millimetres, every object manifold and consistently oriented, every object placed by the build.
# Usage: python3 tools/check-3mf.py file.3mf [expected object count]   (pip install lib3mf). Exit code = problems.
import sys
import lib3mf

path = sys.argv[1]
want = int(sys.argv[2]) if len(sys.argv) > 2 else None
w = lib3mf.get_wrapper()
print("lib3mf %d.%d.%d" % w.GetLibraryVersion())
model = w.CreateModel()
reader = model.QueryReader("3mf")
reader.SetStrictModeActive(True)
problems = 0
try:
    reader.ReadFromFile(path)
except Exception as e:  # strict mode refuses what the specification forbids
    print("✗ lib3mf refused the file:", e)
    sys.exit(1)
for i in range(reader.GetWarningCount()):
    print("✗ warning:", reader.GetWarning(i))
    problems += 1
if model.GetUnit() != lib3mf.ModelUnit.MilliMeter:
    print("✗ unit is not millimetres:", model.GetUnit())
    problems += 1
objects = 0
it = model.GetMeshObjects()
while it.MoveNext():
    o = it.GetCurrentMeshObject()
    objects += 1
    ok = o.IsManifoldAndOriented()
    print("%s object '%s': %d vertices, %d triangles, %s" % ("✓" if ok else "✗", o.GetName(), o.GetVertexCount(), o.GetTriangleCount(),
                                                           "manifold and oriented" if ok else "NOT manifold and oriented"))
    problems += not ok
items = 0
bi = model.GetBuildItems()
while bi.MoveNext():
    items += 1
if items != objects or objects == 0 or (want is not None and objects != want):
    print("✗ %d object(s), %d build item(s)%s" % (objects, items, "" if want is None else ", expected %d" % want))
    problems += 1
print("check-3mf: %d problem(s)" % problems)
sys.exit(problems)
