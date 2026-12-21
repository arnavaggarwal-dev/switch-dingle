"""Board plate of the Pimoroni USB Type-C Plug Breakout (USB 2.0), measured from the dimensioned drawing on the product page.
Frame: footprint-local of KiCad J3 (PinHeader_1x05, pin 1 at origin, rotation 0); x right, y up (KiCad model convention), z up.
Plug points to -x, pin 1 at +y end of the row (screen top), pins run to -y.
"""
import math, sys, os

OUT = sys.argv[1]
Z_HEADER = 2.54          # breakout bottom sits on a standard 2.54 mm header body
T_BOARD = 1.6            # ASSUMED board thickness

import math
# board-local coords: u along the board from the plug-side edge (mm), v across the board, centred on the plug axis
BOARD_L = 17.6; NARROW_L = 5.9; NARROW_W = 13.0; WIDE_W = 23.4
HDR_FROM_RIGHT = 1.9                       # header column distance from the right edge
PITCH = 2.54
# model frame = footprint-local frame of J3 (PinHeader_1x06, pin 1 at origin): x right, y up, z up. Plug points to -x. Pin 1 at the +y end.
U0 = BOARD_L - HDR_FROM_RIGHT              # header column u
def uv2m(u, v): return (u - U0, v - 2.5 * PITCH)   # pin1 is at v=+2.5*pitch (centre of the 6-pin row is the plug axis)

def fillet(poly, radii, n=6):
    out = []
    m = len(poly)
    for i, (p, r) in enumerate(zip(poly, radii)):
        if r <= 0: out.append(p); continue
        a = poly[i - 1]; b = poly[(i + 1) % m]
        va = (a[0] - p[0], a[1] - p[1]); vb = (b[0] - p[0], b[1] - p[1])
        la = math.hypot(*va); lb = math.hypot(*vb)
        va = (va[0] / la, va[1] / la); vb = (vb[0] / lb, vb[1] / lb)
        ang = math.acos(max(-1, min(1, va[0] * vb[0] + va[1] * vb[1])))
        d = r / math.tan(ang / 2)
        t1 = (p[0] + va[0] * d, p[1] + va[1] * d); t2 = (p[0] + vb[0] * d, p[1] + vb[1] * d)
        bis = (va[0] + vb[0], va[1] + vb[1]); lb2 = math.hypot(*bis); bis = (bis[0] / lb2, bis[1] / lb2)
        c = (p[0] + bis[0] * r / math.sin(ang / 2), p[1] + bis[1] * r / math.sin(ang / 2))
        a1 = math.atan2(t1[1] - c[1], t1[0] - c[0]); a2 = math.atan2(t2[1] - c[1], t2[0] - c[0])
        da = (a2 - a1 + math.pi) % (2 * math.pi) - math.pi
        for k in range(n + 1):
            aa = a1 + da * k / n
            out.append((c[0] + r * math.cos(aa), c[1] + r * math.sin(aa)))
    return out

hw, ww = NARROW_W / 2, WIDE_W / 2
outline = [(0, -hw), (NARROW_L, -hw), (NARROW_L, -ww), (BOARD_L, -ww), (BOARD_L, ww), (NARROW_L, ww), (NARROW_L, hw), (0, hw)]
radii   = [1.3,      0,                1.5,             2.4,             2.4,            1.5,           0,           1.3]
board = [uv2m(u, v) for u, v in fillet(outline, radii)]

def ccw(poly):
    a = sum(poly[i][0] * poly[(i + 1) % len(poly)][1] - poly[(i + 1) % len(poly)][0] * poly[i][1] for i in range(len(poly)))
    return poly if a > 0 else poly[::-1]
board = ccw(board)

lines = []
n = [0]
def add(s):
    n[0] += 1
    lines.append(f'#{n[0]}={s};')
    return n[0]
def pt(x, y, z): return add(f"CARTESIAN_POINT('',({x:.6f},{y:.6f},{z:.6f}))")
def dr(x, y, z): return add(f"DIRECTION('',({x:.6f},{y:.6f},{z:.6f}))")
def ax(o, z, x): return add(f"AXIS2_PLACEMENT_3D('',#{o},#{z},#{x})")

def prism(poly, z0, z1, color):
    m = len(poly)
    vb = [add(f"VERTEX_POINT('',#{pt(x, y, z0)})") for x, y in poly]
    vt = [add(f"VERTEX_POINT('',#{pt(x, y, z1)})") for x, y in poly]
    def edge(va, vbv, pa, pb):
        d = (pb[0] - pa[0], pb[1] - pa[1], pb[2] - pa[2]); L = math.sqrt(sum(c * c for c in d))
        v = add(f"VECTOR('',#{dr(d[0] / L, d[1] / L, d[2] / L)},{L:.6f})")
        ln = add(f"LINE('',#{pt(*pa)},#{v})")
        return add(f"EDGE_CURVE('',#{va},#{vbv},#{ln},.T.)")
    eb = [edge(vb[i], vb[(i + 1) % m], (*poly[i], z0), (*poly[(i + 1) % m], z0)) for i in range(m)]
    et = [edge(vt[i], vt[(i + 1) % m], (*poly[i], z1), (*poly[(i + 1) % m], z1)) for i in range(m)]
    ev = [edge(vb[i], vt[i], (*poly[i], z0), (*poly[i], z1)) for i in range(m)]
    oe = lambda e, s: add(f"ORIENTED_EDGE('',*,*,#{e},.{'T' if s else 'F'}.)")
    faces = []
    def face(oes, plane):
        lp = add("EDGE_LOOP('',(" + ",".join(f"#{o}" for o in oes) + "))")
        fb = add(f"FACE_OUTER_BOUND('',#{lp},.T.)")
        faces.append(add(f"ADVANCED_FACE('',(#{fb}),#{plane},.T.)"))
    # top (+z)
    face([oe(et[i], True) for i in range(m)], add(f"PLANE('',#{ax(pt(poly[0][0], poly[0][1], z1), dr(0, 0, 1), dr(1, 0, 0))})"))
    # bottom (-z)
    face([oe(eb[i], False) for i in range(m - 1, -1, -1)], add(f"PLANE('',#{ax(pt(poly[0][0], poly[0][1], z0), dr(0, 0, -1), dr(1, 0, 0))})"))
    for i in range(m):
        j = (i + 1) % m
        dx, dy = poly[j][0] - poly[i][0], poly[j][1] - poly[i][1]; L = math.hypot(dx, dy)
        pl = add(f"PLANE('',#{ax(pt(poly[i][0], poly[i][1], z0), dr(dy / L, -dx / L, 0), dr(dx / L, dy / L, 0))})")
        face([oe(eb[i], True), oe(ev[j], True), oe(et[i], False), oe(ev[i], False)], pl)
    sh = add("CLOSED_SHELL('',(" + ",".join(f"#{f}" for f in faces) + "))")
    return add(f"MANIFOLD_SOLID_BREP('',#{sh})"), color

solids = [prism(board, Z_HEADER, Z_HEADER + T_BOARD, (0.20, 0.22, 0.24))]

# context and product boilerplate
org = add(f"CARTESIAN_POINT('',(0.,0.,0.))")
axes = ax(org, dr(0, 0, 1), dr(1, 0, 0))
ln = add("(LENGTH_UNIT() NAMED_UNIT(*) SI_UNIT(.MILLI.,.METRE.))")
an = add("(NAMED_UNIT(*) PLANE_ANGLE_UNIT() SI_UNIT($,.RADIAN.))")
sa = add("(NAMED_UNIT(*) SI_UNIT($,.STERADIAN.) SOLID_ANGLE_UNIT())")
un = add(f"UNCERTAINTY_MEASURE_WITH_UNIT(LENGTH_MEASURE(1.E-05),#{ln},'distance_accuracy_value','confusion accuracy')")
ctx = add(f"(GEOMETRIC_REPRESENTATION_CONTEXT(3) GLOBAL_UNCERTAINTY_ASSIGNED_CONTEXT((#{un})) GLOBAL_UNIT_ASSIGNED_CONTEXT((#{ln},#{an},#{sa})) REPRESENTATION_CONTEXT('ctx','3D'))")
rep = add("SHAPE_REPRESENTATION('Pimoroni_USBC_plug_breakout_plate',(#%d,%s),#%d)" % (axes, ",".join(f"#{s}" for s, _ in solids), ctx))
appctx = add("APPLICATION_CONTEXT('core data for automotive mechanical design processes')")
add(f"APPLICATION_PROTOCOL_DEFINITION('international standard','automotive_design',2000,#{appctx})")
pc = add(f"PRODUCT_CONTEXT('',#{appctx},'mechanical')")
prod = add(f"PRODUCT('Pimoroni_USBC_plug_breakout_plate','Pimoroni_USBC_plug_breakout_plate','',(#{pc}))")
pf = add(f"PRODUCT_DEFINITION_FORMATION('','',#{prod})")
pdc = add(f"PRODUCT_DEFINITION_CONTEXT('part definition',#{appctx},'design')")
pd = add(f"PRODUCT_DEFINITION('design','',#{pf},#{pdc})")
pds = add(f"PRODUCT_DEFINITION_SHAPE('','',#{pd})")
add(f"SHAPE_DEFINITION_REPRESENTATION(#{pds},#{rep})")
styled = []
for s, (r, g, b) in solids:
    c = add(f"COLOUR_RGB('',{r},{g},{b})")
    f1 = add(f"FILL_AREA_STYLE_COLOUR('',#{c})")
    f2 = add(f"FILL_AREA_STYLE('',(#{f1}))")
    f3 = add(f"SURFACE_STYLE_FILL_AREA(#{f2})")
    f4 = add(f"SURFACE_SIDE_STYLE('',(#{f3}))")
    f5 = add(f"SURFACE_STYLE_USAGE(.BOTH.,#{f4})")
    f6 = add(f"PRESENTATION_STYLE_ASSIGNMENT((#{f5}))")
    styled.append(add(f"STYLED_ITEM('',(#{f6}),#{s})"))
add("MECHANICAL_DESIGN_GEOMETRIC_PRESENTATION_REPRESENTATION('',(" + ",".join(f"#{x}" for x in styled) + f"),#{ctx})")

hdr = """ISO-10303-21;
HEADER;
FILE_DESCRIPTION(('Board plate of Pimoroni USB Type-C Plug Breakout, measured from the product drawing, NOT a manufacturer model. See README.txt'),'2;1');
FILE_NAME('Pimoroni_USBC_plug_breakout_plate.step','2026-11-27T00:00:00',(''),(''),'','','');
FILE_SCHEMA(('AUTOMOTIVE_DESIGN { 1 0 10303 214 1 1 1 1 }'));
ENDSEC;
DATA;
"""
open(OUT, 'w').write(hdr + "\n".join(lines) + "\nENDSEC;\nEND-ISO-10303-21;\n")
xs = [p[0] for p in board]; ys = [p[1] for p in board]
print('entities', n[0], 'extent x %.2f..%.2f (%.2f)  y %.2f..%.2f (%.2f)' % (min(xs), max(xs), max(xs) - min(xs), min(ys), max(ys), max(ys) - min(ys)))
