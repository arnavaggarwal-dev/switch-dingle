"""Builds the KiCad footprint for the Same Sky UP2-AH-1-TH USB-A plug (through hole, right angle).
Hole pattern: Same Sky datasheet up2-ah-th.pdf, page 2, "Recommended PCB Layout - Top View".
  4 contact holes d1.0, pitch 2.5 / 2.0 / 2.5 (7.00 overall)
  2 locating holes d1.0 (the d0.85 posts), 2.0 mm from the contact row toward the plug, 4.5 apart
  2 shield slots 1.0 x 2.2, 12.0 apart, same row as the posts (+0.2 from the datasheet's 0.20 dimension)
Footprint frame: origin on the contact row centre, plug tip points +x, body lies over x = 1.1 .. 19.9 (18.8 long).
Pin order (the datasheet numbers no pins): standard USB-A plug. Looking into the plug with the contacts facing up,
pin 1 (VBUS) is on the RIGHT, so here pin 1 is at y=-3.5 and pin 4 (GND) at y=+3.5.
Matches KiCad's stock plug footprints (CNCTech 1001-011-01101, Molex 48037-2200, Connfly DS1098).
Run with KiCad's python:  python make_footprint.py
"""
import pcbnew, os
mm = pcbnew.FromMM
V = lambda x, y: pcbnew.VECTOR2I(mm(x), mm(y))
HERE = os.path.dirname(os.path.abspath(__file__))
LIB = os.path.join(HERE, 'SameSky.pretty')
NAME = 'USB_A_SameSky_UP2-AH-1-TH_Horizontal'

fp = pcbnew.FOOTPRINT(None)
fp.SetFPID(pcbnew.LIB_ID('SameSky', NAME))
fp.SetReference('J**'); fp.SetValue('UP2-AH-1-TH')
fp.SetLibDescription('Same Sky UP2-AH-1-TH USB 2.0 Type-A plug, through hole, right angle. Pattern from datasheet up2-ah-th.pdf rev 1.07')
fp.SetKeywords('usb plug type a through hole right angle')
fp.SetAttributes(pcbnew.FP_THROUGH_HOLE)

def pad(num, x, y, shape, size, drill, kind, drill_oval=None):
    p = pcbnew.PAD(fp)
    p.SetNumber(num)
    p.SetShape(shape)
    p.SetSize(V(*size))
    p.SetAttribute(kind)
    if drill_oval:
        p.SetDrillShape(pcbnew.PAD_DRILL_SHAPE_OBLONG); p.SetDrillSize(V(*drill_oval))
    else:
        p.SetDrillSize(V(drill, drill))
    p.SetPosition(V(x, y))
    if kind == pcbnew.PAD_ATTRIB_PTH:
        p.SetLayerSet(pcbnew.PAD.PTHMask())
    else:
        p.SetLayerSet(pcbnew.PAD.UnplatedHoleMask())
    fp.Add(p)
    return p

# contacts: pin 1 at -y end
for n, y in ((1, -3.5), (2, -1.0), (3, 1.0), (4, 3.5)):
    pad(str(n), 0, y, pcbnew.PAD_SHAPE_RECT if n == 1 else pcbnew.PAD_SHAPE_CIRCLE, (1.7, 1.7), 1.0, pcbnew.PAD_ATTRIB_PTH)
# locating posts (unplated)
for y in (2.25, -2.25):
    pad('', 2.0, y, pcbnew.PAD_SHAPE_CIRCLE, (1.0, 1.0), 1.0, pcbnew.PAD_ATTRIB_NPTH)
# shield slots
for y in (6.0, -6.0):
    pad('SH', 2.2, y, pcbnew.PAD_SHAPE_OVAL, (3.4, 2.0), 0, pcbnew.PAD_ATTRIB_PTH, drill_oval=(2.2, 1.0))

def line(layer, a, b, w):
    s = pcbnew.PCB_SHAPE(fp); s.SetShape(pcbnew.SHAPE_T_SEGMENT); s.SetLayer(layer)
    s.SetStart(V(*a)); s.SetEnd(V(*b)); s.SetWidth(mm(w)); fp.Add(s)
def rect(layer, x0, y0, x1, y1, w):
    for a, b in (((x0, y0), (x1, y0)), ((x1, y0), (x1, y1)), ((x1, y1), (x0, y1)), ((x0, y1), (x0, y0))): line(layer, a, b, w)

# fab: plug body 18.8 x 12.0 lying over x 1.1..19.9
rect(pcbnew.F_Fab, 1.1, -6.0, 19.9, 6.0, 0.1)
# silk: back edge of the body next to the pads and the keep-in area, trimmed away from the holes
line(pcbnew.F_SilkS, (1.1, -4.7), (1.1, -4.4), 0.12)
line(pcbnew.F_SilkS, (1.1, 4.7), (1.1, 4.4), 0.12)
# courtyard
rect(pcbnew.F_CrtYd, -1.5, -7.0, 19.9, 7.0, 0.05)
# board edge reference (where the PCB edge should sit when the plug overhangs it): x = 5.0
line(pcbnew.Dwgs_User, (5.0, -7.0), (5.0, 7.0), 0.1)

# 3D model: user-supplied Same Sky STEP, plug lying on the board, tails into the holes
m = pcbnew.FP_3DMODEL()
m.m_Filename = '${KIPRJMOD}/../parts/samesky_up2_ah_1_th/zip_contents/Same_Sky_UP2-AH-1-TH.step'
m.m_Scale = pcbnew.VECTOR3D(1, 1, 1)
m.m_Rotation = pcbnew.VECTOR3D(-90, 0, 180)
m.m_Offset = pcbnew.VECTOR3D(19.9, 0, 0.35)
m.m_Show = True
fp.Add3DModel(m)

for t in (fp.Reference(), fp.Value()):
    t.SetLayer(pcbnew.F_Fab)
fp.Reference().SetLayer(pcbnew.F_SilkS)
fp.Reference().SetPosition(V(10, -8.5)); fp.Value().SetPosition(V(10, 8.5))

os.makedirs(LIB, exist_ok=True)
io = pcbnew.PCB_IO_KICAD_SEXPR()
io.FootprintSave(LIB, fp)
print('saved', os.path.join(LIB, NAME + '.kicad_mod'))
