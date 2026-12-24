"""Draws docs/images/units-glass.svg and units-mask.svg, the drawings on the units page.

    python tools/make_units_diagrams.py

Positions and sizes are in the drawing's own pixels, not to scale with any set."""
import math, os, pathlib
os.chdir(pathlib.Path(__file__).resolve().parent.parent)
# The Commodore 64's colours, as in testcards/c64-pal.png.
BACK,LIGHT,INK,MARK,PHOSPHOR="#37358f","#6f6dc7","#ffffff","#c8ca70","#99db92"
DIM="#c3c2f2" # a paler light blue, so that small notes can be read
RGB=("#e2433b","#2fae4a","#3c6fe0")
o=[]
def t(x,y,s,size=15,anchor="start",colour=INK,weight="normal"):
    s=s.replace("&","&amp;").replace("<","&lt;")
    o.append(f'<text x="{x:.1f}" y="{y:.1f}" font-family="Arial,sans-serif" font-size="{size}" text-anchor="{anchor}" fill="{colour}" font-weight="{weight}">{s}</text>')
def line(x1,y1,x2,y2,c=MARK,w=1.5,dash=""):
    d=f' stroke-dasharray="{dash}"' if dash else ""
    o.append(f'<line x1="{x1:.1f}" y1="{y1:.1f}" x2="{x2:.1f}" y2="{y2:.1f}" stroke="{c}" stroke-width="{w}"{d}/>')
def head(x,y,ang,c=MARK):
    pts=[(x,y)]+[(x-9*math.cos(ang+s),y-9*math.sin(ang+s)) for s in (0.38,-0.38)]
    o.append(f'<polygon points="{" ".join(f"{a:.1f},{b:.1f}" for a,b in pts)}" fill="{c}"/>')
def dim(x1,y1,x2,y2,c=MARK):
    """A measurement: a line with an arrowhead at both ends."""
    line(x1,y1,x2,y2,c); a=math.atan2(y2-y1,x2-x1); head(x2,y2,a,c); head(x1,y1,a+math.pi,c)
def rect(x,y,w,h,fill,rx=0,stroke="none",sw=1):
    o.append(f'<rect x="{x:.1f}" y="{y:.1f}" width="{w:.1f}" height="{h:.1f}" rx="{rx:.1f}" fill="{fill}" stroke="{stroke}" stroke-width="{sw}"/>')
def path(d,fill="none",stroke=INK,w=1.5,dash=""):
    ds=f' stroke-dasharray="{dash}"' if dash else ""
    o.append(f'<path d="{d}" fill="{fill}" stroke="{stroke}" stroke-width="{w}"{ds}/>')
def save(name,W,H):
    svg=f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" viewBox="0 0 {W} {H}">\n<rect width="{W}" height="{H}" fill="{LIGHT}"/>\n<rect x="10" y="10" width="{W-20}" height="{H-20}" fill="{BACK}"/>\n'+"\n".join(o)+"\n</svg>\n"
    pathlib.Path("docs/images/"+name).write_text(svg,encoding="utf-8"); o.clear()

# ---------------- the glass ----------------
t(30,34,"The screen and its glass",22,weight="bold")
# front view
t(30,76,"Seen from the front",16,weight="bold")
rect(60,100,320,240,LIGHT,18,INK,2)
dim(60,366,380,366); t(220,388,"screen.widthMm",anchor="middle",colour=MARK)
dim(404,100,404,340); t(414,224,"screen.heightMm",colour=MARK)
t(220,215,"visible picture",anchor="middle",colour=DIM)
# cross-section seen from above: the viewer below, the face bulging towards them
t(560,76,"Cut across the middle, seen from above",16,weight="bold")
cx,cy,R,T=790,690,520,46
def arc(r,a): return (cx+r*math.sin(a), cy-r*math.cos(a))
half=math.asin(200/R)
# the viewer is below the face, so the circle's centre is above it: mirror the arc
def pt(r,a): x,y=arc(r,a); return x, 2*200-y+ (0)
top=170; ccx,ccy=790,-230
def p(r,a): return (ccx+r*math.sin(a), ccy+r*math.cos(a))
Ro=520; Ri=Ro-T; A=0.42
f0,f1=p(Ro,-A),p(Ro,A); b1,b0=p(Ri,A),p(Ri,-A)
path(f"M {f0[0]:.1f} {f0[1]:.1f} A {Ro} {Ro} 0 0 0 {f1[0]:.1f} {f1[1]:.1f} L {b1[0]:.1f} {b1[1]:.1f} A {Ri} {Ri} 0 0 1 {b0[0]:.1f} {b0[1]:.1f} Z",LIGHT,INK,2)
i0,i1=p(Ri-4,-A),p(Ri-4,A)
path(f"M {i0[0]:.1f} {i0[1]:.1f} A {Ri-4} {Ri-4} 0 0 0 {i1[0]:.1f} {i1[1]:.1f}",stroke=PHOSPHOR,w=6)
t(590,150,"phosphor, on the inside face",13,colour=PHOSPHOR); line(660,156,i0[0]+55,p(Ri-4,-0.3)[1]-6,PHOSPHOR,1)
# radius: from the centre of curvature to the front face
o.append(f'<circle cx="{ccx}" cy="120" r="4" fill="{MARK}"/>')
t(ccx,108,"centre of curvature (not to scale)",13,"middle",DIM)
e=p(Ro,0.36); line(ccx,120,e[0],e[1],MARK,1.5,"7 4"); head(e[0],e[1],math.atan2(e[1]-120,e[0]-ccx))
t(912,156,"glass.radiusMm",colour=MARK); t(912,174,"to the FRONT face",13,colour=MARK)
# thickness
a=-0.17; q0,q1=p(Ri,a),p(Ro,a); dim(q0[0],q0[1],q1[0],q1[1])
t(q1[0]-8,q1[1]+22,"glass.thicknessMm",anchor="end",colour=MARK)
# viewing distance and ray
front=p(Ro,0)
dim(ccx,front[1]+4,ccx,455); t(ccx+12,400,"glass.viewingDistanceMm",colour=MARK); t(ccx+12,418,"eye to the middle of the front face",13,colour=DIM)
o.append(f'<ellipse cx="{ccx}" cy="468" rx="20" ry="11" fill="{BACK}" stroke="{INK}" stroke-width="2"/><circle cx="{ccx}" cy="468" r="6" fill="{INK}"/>')
t(ccx,498,"viewer",anchor="middle",colour=DIM)
t(505,392,"glass.index: refractive index of the glass",13,colour=INK)
t(505,412,"glass.transmission: how much the tint passes",13,colour=INK)
# the three shapes
t(30,450,"glass.shape",16,weight="bold",colour=MARK)
for k,(n,d) in enumerate((("spherical","curved across and down"),("cylindrical","curved across, straight down"),("flat","no curve; radius unused"))):
    x=30+k*165
    if n=="spherical": path(f"M {x+10} 490 Q {x+65} 470 {x+120} 490 Q {x+134} 530 {x+120} 570 Q {x+65} 590 {x+10} 570 Q {x-4} 530 {x+10} 490 Z",LIGHT,INK,2)
    elif n=="cylindrical": path(f"M {x+10} 488 Q {x+65} 470 {x+120} 488 L {x+120} 570 Q {x+65} 552 {x+10} 570 Z",LIGHT,INK,2)
    else: rect(x+10,480,110,90,LIGHT,4,INK,2)
    t(x+65,612,n,14,"middle",weight="bold"); t(x+65,630,d,12,"middle",DIM)
save("units-glass.svg",1080,660)

# ---------------- the mask and the spot ----------------
t(30,34,"The mask and the beam spot",22,weight="bold")
P,S,fill,sfill,rnd=150,180,0.7,0.8,0.7   # drawn sizes: one triad, one slot period
def slot_panel(x0,y0):
    t(x0,y0-44,'Slot mask  (mask.type "slot")',16,weight="bold")
    rect(x0,y0,3*P,2*S+20,"#000000")
    w=P*fill/3; r=rnd*w/2
    for tri in range(3):
        off=(S/2 if tri%2 else 0)
        for c in range(3):
            x=x0+tri*P+P*c/3+P*(1-fill)/6
            for n in range(-1,3):
                ya=y0+off+n*S+S*(1-sfill)/2; yb=ya+S*sfill
                top,bot=max(ya,y0),min(yb,y0+2*S+20)
                if bot-top>2*r: rect(x,top,w,bot-top,RGB[c],r)
    # pitch: red to the next red
    xa=x0+P*(1-fill)/6+w/2; dim(xa,y0-14,xa+P,y0-14); t(xa+P/2,y0-20,"mask.pitchMm",anchor="middle",colour=MARK)
    for x in (xa,xa+P): line(x,y0-18,x,y0+30,MARK,1,"3 3")
    # slot pitch: down one column
    ya=y0+S*(1-sfill)/2; xr=x0+3*P+22
    xc=x0+2*P+P*2/3+P*(1-fill)/6+w
    dim(xr,ya,xr,ya+S); t(xr+8,ya+S/2,"mask.slotPitchMm",colour=MARK)
    for y in (ya,ya+S): line(xc+2,y,xr+6,y,MARK,1,"3 3")
    return w,r
w,r=slot_panel(40,130)
y1=130+2*S+20
# close-up of one third of a triad
bx,by=690,130
t(bx,by-44,"One slot, close up",16,weight="bold")
third,period=150,240; W_,H_=third*fill,period*sfill; R_=rnd*W_/2
rect(bx,by,third,period,"#000000"); rect(bx+(third-W_)/2,by+(period-H_)/2,W_,H_,RGB[1],R_)
dim(bx,by+period+22,bx+third,by+period+22); t(bx+third/2,by+period+42,"a third of the pitch",13,"middle",DIM)
dim(bx+(third-W_)/2,by+period/2,bx+(third+W_)/2,by+period/2,"white")
t(bx+third+14,by+period/2-6,"mask.stripeFill",colour=MARK); t(bx+third+14,by+period/2+12,"lit width ÷ a third of the pitch",12,colour=DIM)
dim(bx+third+170,by,bx+third+170,by+period,DIM); t(bx+third+180,by+period/2,"slot pitch",13,colour=DIM)
dim(bx+third/2+18,by+(period-H_)/2,bx+third/2+18,by+(period+H_)/2,"white")
t(bx+third+14,by+52,"mask.slotFill",colour=MARK); t(bx+third+14,by+70,"lit height ÷ slot pitch",12,colour=DIM)
line(bx+third+10,by+48,bx+third/2+22,by+48,MARK,1)
t(bx+third+14,by+period-30,"mask.slotRound",colour=MARK); t(bx+third+14,by+period-12,"0 square ends, 1 half circles",12,colour=DIM)
line(bx+third+10,by+period-32,bx+third-(third-W_)/2-6,by+(period+H_)/2-8,MARK,1)
# grille and dots
y2=y1+90
t(40,y2,'Aperture grille  ("grille")',16,weight="bold")
g=90; rect(40,y2+40,3*g,170,"#000000")
for tri in range(3):
    for c in range(3): rect(40+tri*g+g*c/3+g*(1-fill)/6,y2+40,g*fill/3,170,RGB[c])
for yy in (y2+40+170/3,y2+40+340/3): line(40,yy,40+3*g,yy,"#000000",3)
xa=40+g*(1-fill)/6+g*fill/6; dim(xa,y2+28,xa+g,y2+28); t(xa+g/2,y2+22,"mask.pitchMm",13,"middle",MARK)
t(40,y2+232,"Dark lines: mask.damperWires (0 to 3; here 2)",13,colour=MARK)
t(390,y2,'Dot mask  ("dot")',16,weight="bold")
D=80; rad=D*0.85/(2*math.sqrt(3)); ox,oy=420,y2+70
rect(390,y2+40,270,170,"#000000")
for j in range(-1,4):
    for i in range(-2,5):
        for c in range(3):
            x=ox+i*D+j*D/2+c*D/2; y=oy+j*D*math.sqrt(3)/2+c*D*math.sqrt(3)/6
            if 390+rad<x<660-rad and y2+40+rad<y<y2+210-rad: o.append(f'<circle cx="{x:.1f}" cy="{y:.1f}" r="{rad:.1f}" fill="{RGB[c]}"/>')
dim(ox,oy,ox+D,oy,"white"); t(525,y2+32,"mask.pitchMm: same colour to same colour",13,"middle",MARK)
t(390,y2+232,"mask.stripeFill: dot size, 1 = dots touching",13,colour=MARK)
# the spot
sx,sy=700,y2
t(sx,sy,"Beam spot (on the phosphor)",16,weight="bold")
ex,ey=sx+110,sy+110
for k,op in ((2,0.18),(1.5,0.3),(1,0.55),(0.5,0.9)):
    o.append(f'<ellipse cx="{ex}" cy="{ey}" rx="{42*k}" ry="{28*k}" fill="{MARK}" fill-opacity="{op:.2f}"/>')
o.append(f'<ellipse cx="{ex}" cy="{ey}" rx="42" ry="28" fill="none" stroke="{INK}" stroke-dasharray="4 3"/>')
dim(ex,ey,ex+42,ey,INK); dim(ex,ey,ex,ey-28,INK)
line(ex+42,ey,ex+112,ey,MARK,1); t(ex+116,ey-4,"beam.horizontalSpot",colour=MARK); t(ex+116,ey+14,"sigma, in 1/320 of the width",12,colour=DIM)
line(ex,ey-28,ex+112,ey-52,MARK,1); t(ex+116,ey-54,"beam.spotDark / spotBright",colour=MARK); t(ex+116,ey-36,"sigma, in 1/240 of the height;",12,colour=DIM); t(ex+116,ey-20,"grows as the beam gets brighter",12,colour=DIM)
t(sx,sy+196,"Sigma is the radius of the outline. Half-brightness width = 2.35 × sigma.",12,colour=DIM)
t(sx,sy+214,"beam.videoAmp blurs the signal sideways before the spot does.",12,colour=DIM)
save("units-mask.svg",1180,y2+260)
