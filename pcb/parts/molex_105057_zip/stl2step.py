"""Convert Molex 1050570001.stl (TraceParts export) to a faceted-brep STEP aligned to KiCad's USB_A_Molex_105057_Vertical footprint.
No geometry is changed except a rigid transform (rotation + translation):
  STL (x, y, z)  ->  KiCad model frame (x', y', z') = (-x + 3.5, z + 1.9, y + 11.5)
  (x' right, y' up on screen = -footprint y, z' up; PCB top at z'=0; mouth at z'=11.5)"""
import struct, sys
src, dst = sys.argv[1], sys.argv[2]
d = open(src, 'rb').read(); n = struct.unpack('<I', d[80:84])[0]
tx = lambda x, y, z: (-x + 3.5, z + 1.9, y + 11.5)
pts = {}; plist = []; tris = []
def pid(p):
    k = (round(p[0], 4), round(p[1], 4), round(p[2], 4))
    if k not in pts:
        pts[k] = len(plist) + 1; plist.append(k)
    return pts[k]
for i in range(n):
    v = struct.unpack('<12f', d[84 + 50 * i:84 + 50 * i + 48])
    t = [pid(tx(*v[k:k + 3])) for k in (3, 6, 9)]
    if len(set(t)) == 3: tris.append(t)
L = []
c = [0]
def add(s):
    c[0] += 1; L.append(f'#{c[0]}={s};'); return c[0]
import math
cp = [add(f"CARTESIAN_POINT('',({x:.4f},{y:.4f},{z:.4f}))") for x, y, z in plist]
vt = [add(f"VERTEX_POINT('',#{p})") for p in cp]
dcache = {}
edges = {}
def edge(i, j):
    """returns (edge_id, forward_flag) for the directed pair i->j (0-based point indices)"""
    key = (min(i, j), max(i, j))
    if key not in edges:
        a, b = key
        pa, pb = plist[a], plist[b]
        d = (pb[0] - pa[0], pb[1] - pa[1], pb[2] - pa[2]); Ln = math.sqrt(sum(q * q for q in d))
        v = add(f"VECTOR('',#{add('DIRECTION(' + chr(39) + chr(39) + ',(%.6f,%.6f,%.6f))' % (d[0] / Ln, d[1] / Ln, d[2] / Ln))},{Ln:.6f})")
        ln_ = add(f"LINE('',#{cp[a]},#{v})")
        edges[key] = add(f"EDGE_CURVE('',#{vt[a]},#{vt[b]},#{ln_},.T.)")
    return edges[key], (i < j)
faces = []
for a1, b1, c1 in tris:
    ia, ib, ic = a1 - 1, b1 - 1, c1 - 1
    pa, pb, pc = plist[ia], plist[ib], plist[ic]
    u = (pb[0] - pa[0], pb[1] - pa[1], pb[2] - pa[2]); w = (pc[0] - pa[0], pc[1] - pa[1], pc[2] - pa[2])
    nx, ny, nz = u[1] * w[2] - u[2] * w[1], u[2] * w[0] - u[0] * w[2], u[0] * w[1] - u[1] * w[0]
    nl = math.sqrt(nx * nx + ny * ny + nz * nz)
    if nl < 1e-12: continue
    ul = math.sqrt(sum(q * q for q in u))
    pl = add(f"PLANE('',#{add('AXIS2_PLACEMENT_3D(' + chr(39) + chr(39) + ',#%d,#%d,#%d)' % (cp[ia], add('DIRECTION(' + chr(39) + chr(39) + ',(%.6f,%.6f,%.6f))' % (nx / nl, ny / nl, nz / nl)), add('DIRECTION(' + chr(39) + chr(39) + ',(%.6f,%.6f,%.6f))' % (u[0] / ul, u[1] / ul, u[2] / ul))))})")
    oes = []
    for p, q in ((ia, ib), (ib, ic), (ic, ia)):
        e, fwd = edge(p, q)
        oes.append(add(f"ORIENTED_EDGE('',*,*,#{e},.{'T' if fwd else 'F'}.)"))
    lp = add("EDGE_LOOP('',(" + ",".join(f"#{o}" for o in oes) + "))")
    fb = add(f"FACE_OUTER_BOUND('',#{lp},.T.)")
    faces.append(add(f"ADVANCED_FACE('',(#{fb}),#{pl},.T.)"))
sh = add("CLOSED_SHELL('',(" + ",".join(f"#{f}" for f in faces) + "))")
solid = add(f"MANIFOLD_SOLID_BREP('',#{sh})")
org = add("CARTESIAN_POINT('',(0.,0.,0.))")
zd = add("DIRECTION('',(0.,0.,1.))"); xd = add("DIRECTION('',(1.,0.,0.))")
axes = add(f"AXIS2_PLACEMENT_3D('',#{org},#{zd},#{xd})")
ln = add("(LENGTH_UNIT() NAMED_UNIT(*) SI_UNIT(.MILLI.,.METRE.))")
an = add("(NAMED_UNIT(*) PLANE_ANGLE_UNIT() SI_UNIT($,.RADIAN.))")
sa = add("(NAMED_UNIT(*) SI_UNIT($,.STERADIAN.) SOLID_ANGLE_UNIT())")
un = add(f"UNCERTAINTY_MEASURE_WITH_UNIT(LENGTH_MEASURE(1.E-05),#{ln},'distance_accuracy_value','confusion accuracy')")
ctx = add(f"(GEOMETRIC_REPRESENTATION_CONTEXT(3) GLOBAL_UNCERTAINTY_ASSIGNED_CONTEXT((#{un})) GLOBAL_UNIT_ASSIGNED_CONTEXT((#{ln},#{an},#{sa})) REPRESENTATION_CONTEXT('ctx','3D'))")
rep = add(f"SHAPE_REPRESENTATION('Molex_1050570001',(#{axes},#{solid}),#{ctx})")
app = add("APPLICATION_CONTEXT('core data for automotive mechanical design processes')")
add(f"APPLICATION_PROTOCOL_DEFINITION('international standard','automotive_design',2000,#{app})")
pc = add(f"PRODUCT_CONTEXT('',#{app},'mechanical')")
pr = add(f"PRODUCT('Molex_1050570001','Molex_1050570001','',(#{pc}))")
pf = add(f"PRODUCT_DEFINITION_FORMATION('','',#{pr})")
pdc = add(f"PRODUCT_DEFINITION_CONTEXT('part definition',#{app},'design')")
pd = add(f"PRODUCT_DEFINITION('design','',#{pf},#{pdc})")
pds = add(f"PRODUCT_DEFINITION_SHAPE('','',#{pd})")
add(f"SHAPE_DEFINITION_REPRESENTATION(#{pds},#{rep})")
col = add("COLOUR_RGB('',0.78,0.79,0.82)")
f1 = add(f"FILL_AREA_STYLE_COLOUR('',#{col})"); f2 = add(f"FILL_AREA_STYLE('',(#{f1}))"); f3 = add(f"SURFACE_STYLE_FILL_AREA(#{f2})")
f4 = add(f"SURFACE_SIDE_STYLE('',(#{f3}))"); f5 = add(f"SURFACE_STYLE_USAGE(.BOTH.,#{f4})"); f6 = add(f"PRESENTATION_STYLE_ASSIGNMENT((#{f5}))")
st = add(f"STYLED_ITEM('',(#{f6}),#{solid})")
add(f"MECHANICAL_DESIGN_GEOMETRIC_PRESENTATION_REPRESENTATION('',(#{st}),#{ctx})")
hdr = "ISO-10303-21;\nHEADER;\nFILE_DESCRIPTION(('Molex 1050570001 converted from STL, aligned to KiCad footprint USB_A_Molex_105057_Vertical'),'2;1');\nFILE_NAME('1050570001_aligned.step','2026-11-27T00:00:00',(''),(''),'','','');\nFILE_SCHEMA(('AUTOMOTIVE_DESIGN { 1 0 10303 214 1 1 1 1 }'));\nENDSEC;\nDATA;\n"
open(dst, 'w').write(hdr + "\n".join(L) + "\nENDSEC;\nEND-ISO-10303-21;\n")
xs = [p[0] for p in plist]; ys = [p[1] for p in plist]; zs = [p[2] for p in plist]
print('triangles', len(tris), 'points', len(plist))
print('x %.2f..%.2f  y %.2f..%.2f  z %.2f..%.2f' % (min(xs), max(xs), min(ys), max(ys), min(zs), max(zs)))
