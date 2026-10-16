# Writes tests/fixtures/3mf with lib3mf, the 3MF Consortium's reference library (pip install lib3mf; these were
# written with lib3mf 2.5.0). core_test reads them with Facet's reader and checks the volumes and bounds below.
# Usage: python3 tools/make-3mf-fixtures.py tests/fixtures/3mf
import sys
import lib3mf

out = sys.argv[1]
w = lib3mf.get_wrapper()

def pos(x, y, z):
    p = lib3mf.Position(); p.Coordinates[0] = x; p.Coordinates[1] = y; p.Coordinates[2] = z; return p
def tri(a, b, c):
    t = lib3mf.Triangle(); t.Indices[0] = a; t.Indices[1] = b; t.Indices[2] = c; return t
def box(m, name, sx, sy, sz):
    o = m.AddMeshObject(); o.SetName(name)
    v = [pos(x * sx, y * sy, z * sz) for z in (0, 1) for y in (0, 1) for x in (0, 1)]
    f = [(0,2,1),(1,2,3),(4,5,6),(5,7,6),(0,1,4),(1,5,4),(2,6,3),(3,6,7),(0,4,2),(2,4,6),(1,3,5),(3,7,5)]
    o.SetGeometry(v, [tri(*t) for t in f])
    assert o.IsManifoldAndOriented(), name
    return o
def xf(rows):  # rows: 4 rows of 3 (3MF row-vector convention: last row is translation)
    t = lib3mf.Transform()
    for i in range(4):
        for j in range(3): t.Fields[i][j] = rows[i][j]
    return t
def save(m, name):
    m.QueryWriter("3mf").WriteToFile(f"{out}/{name}.3mf")

# 1. a 10 x 4 x 2 box turned 90° about Z and moved (10, 20, 30): volume 80, x 6..10, y 20..30, z 30..32 (x' = 10 - y, y' = x + 20)
m = w.CreateModel(); b = box(m, "box", 10, 4, 2)
m.AddBuildItem(b, xf([[0,1,0],[-1,0,0],[0,0,1],[10,20,30]])); save(m, "turned")
# 2. inches: a 1 x 1 x 1 in cube = 16387.064 mm3, 25.4 mm sides
m = w.CreateModel(); m.SetUnit(lib3mf.ModelUnit.Inch); b = box(m, "inch", 1, 1, 1)
m.AddBuildItem(b, w.GetIdentityTransform()); save(m, "inch")
# 3. components: one 2 mm cube used twice inside an assembly, the assembly placed twice: 4 cubes, 32 mm3
m = w.CreateModel(); c = box(m, "cube", 2, 2, 2)
asm = m.AddComponentsObject(); asm.SetName("pair")
asm.AddComponent(c, xf([[1,0,0],[0,1,0],[0,0,1],[0,0,0]])); asm.AddComponent(c, xf([[1,0,0],[0,1,0],[0,0,1],[5,0,0]]))
m.AddBuildItem(asm, w.GetIdentityTransform()); m.AddBuildItem(asm, xf([[1,0,0],[0,1,0],[0,0,1],[0,10,0]])); save(m, "components")
# 4. a mirror (negative determinant): the box flipped in X, volume must stay +80 with x -10..0
m = w.CreateModel(); b = box(m, "mirrored", 10, 4, 2)
m.AddBuildItem(b, xf([[-1,0,0],[0,1,0],[0,0,1],[0,0,0]])); save(m, "mirror")
# 5. scaled by 2 in a transform and in micrometres: 1000 µm cube scaled 2 = 2 mm cube, 8 mm3
m = w.CreateModel(); m.SetUnit(lib3mf.ModelUnit.MicroMeter); b = box(m, "micro", 1000, 1000, 1000)
m.AddBuildItem(b, xf([[2,0,0],[0,2,0],[0,0,2],[0,0,0]])); save(m, "micron")
print("written")
