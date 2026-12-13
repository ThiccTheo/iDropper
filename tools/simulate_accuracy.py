"""Simulates how close the iDropper gets on the 24 ColorChecker patches, and draws
docs/accuracy-sim.png.

Takes each patch's published reflectance spectrum (BabelColor average), reduces it to the
AS7343's 11 visible bands using the datasheet center wavelengths and FWHMs, then runs the
same color math as color_math.h: linear between band centers, flat past the ends, D65,
CIE 1931 2 deg, CIELAB and sRGB. Compares that with the color of the full spectrum (dE CIE76).
Two modes: 'point' reads the spectrum exactly at each band center, 'band' averages it over a
Gaussian as wide as the band (the figure uses 'band'). Sensor noise, the LED's spectrum and
the white card are not modeled.

Prints mean, median and worst dE for both modes and every patch in band mode. With a second
path it also writes all of it (spectra, samples, Lab, sRGB) as JSON.

Needs: pip install numpy scipy matplotlib colour-science

Usage: python -I tools/simulate_accuracy.py   (or pass: out.png [results.json])
"""
import json
import math
import os
import sys

import colour
import matplotlib
import numpy as np

matplotlib.use('Agg')
import matplotlib.pyplot as plt
from matplotlib.patches import PathPatch, Rectangle
from matplotlib.path import Path
from scipy.interpolate import PchipInterpolator

out_png = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "docs", "accuracy-sim.png")
out_json = sys.argv[2] if len(sys.argv) > 2 else None

# ---------------- simulation ----------------
wl = np.arange(380, 781, 10)
cc = colour.SDS_COLOURCHECKERS['BabelColor Average']
names = list(cc.keys())
R = np.array([cc[n].copy().align(colour.SpectralShape(380,780,10)).values for n in names])  # 24 x 41
cmfs = colour.MSDS_CMFS['CIE 1931 2 Degree Standard Observer'].copy().align(colour.SpectralShape(380,780,10)).values
d65 = colour.SDS_ILLUMINANTS['D65'].copy().align(colour.SpectralShape(380,780,10)).values
# firmware pipeline (color_math.h)
k = (d65*cmfs[:,1]).sum()
def xyz(r): return np.array([(r*d65*cmfs[:,i]).sum()/k for i in range(3)])
W = xyz(np.ones(41))
def f(t): return np.where(t > 216/24389, np.cbrt(t), (24389/27*t+16)/116)
def lab(X):
    fx,fy,fz = f(X/W); return np.array([116*fy-16, 500*(fx-fy), 200*(fy-fz)])
def srgb(X):
    X = X*np.array([0.95047,1,1.08883])/W
    M = np.array([[3.2404542,-1.5371385,-0.4985314],[-0.9692660,1.8760108,0.0415560],[0.0556434,-0.2040259,1.0572252]])
    c = np.clip(M@X,0,1); return np.where(c<=0.0031308,12.92*c,1.055*c**(1/2.4)-0.055)
centers = np.array([405,425,450,475,515,550,555,600,640,690,745],float)
fwhm    = np.array([30,22,55,30,40,35,100,80,50,55,60],float)
fine = np.arange(380,781,1)
def recon(samples):  # firmware: linear between centers, flat past ends
    return np.interp(wl, centers, samples)
results = {}
for mode in ['point','band']:
    out=[]
    for r in R:
        rf = np.interp(fine, wl, r)
        if mode=='point': s = np.interp(centers, fine, rf)
        else:
            s=[]
            for c,w in zip(centers,fwhm):
                g = np.exp(-4*np.log(2)*(fine-c)**2/w**2); s.append((rf*g).sum()/g.sum())
            s=np.array(s)
        rr = recon(s)
        L0, L1 = lab(xyz(r)), lab(xyz(rr))
        out.append(dict(s=s.tolist(), rec=rr.tolist(), lab_true=L0.tolist(), lab_sim=L1.tolist(),
            de76=float(np.linalg.norm(L0-L1)), de00=float(colour.delta_E(L0,L1,method='CIE 2000')),
            rgb_true=srgb(xyz(r)).tolist(), rgb_sim=srgb(xyz(rr)).tolist()))
    results[mode]=out
    d76=np.array([o['de76'] for o in out]); d00=np.array([o['de00'] for o in out])
    print(mode, 'dE76 mean %.2f median %.2f max %.2f (%s) | dE00 mean %.2f max %.2f | patches dE00<2.3: %d/24'%(d76.mean(),np.median(d76),d76.max(),names[d76.argmax()],d00.mean(),d00.max(),(d00<2.3).sum()))
for n,o in zip(names,results['band']): print('%-15s dE76 %5.2f dE00 %5.2f'%(n,o['de76'],o['de00']))
if out_json:
    with open(out_json, 'w') as fp:
        json.dump(dict(names=names, wl=wl.tolist(), R=R.tolist(), centers=centers.tolist(), fwhm=fwhm.tolist(), res=results), fp)

# ---------------- figure ----------------
res = results['band']
TXT, TXT2 = '#191919', '#666666'
import logging; logging.getLogger('matplotlib.font_manager').setLevel(logging.ERROR)  # quiet about missing fonts
# docs/accuracy-sim.png was drawn in Inter; the others are close enough that the titles still fit
plt.rcParams.update({'font.family':['Inter','Segoe UI','Helvetica','Arial','DejaVu Sans'],'font.size':10,'text.color':TXT,'axes.labelcolor':TXT,'xtick.color':TXT2,'ytick.color':TXT2,'axes.edgecolor':'#bbbbbb'})
def wlrgb(nm):  # rough color of a wavelength, for the spectrum fill and bars
    r=g=b=0.0
    if nm<440: r=-(nm-440)/60; b=1
    elif nm<490: g=(nm-440)/50; b=1
    elif nm<510: g=1; b=-(nm-510)/20
    elif nm<580: r=(nm-510)/70; g=1
    elif nm<645: r=1; g=-(nm-645)/65
    else: r=1
    f = 0.4+0.6*(nm-380)/40 if nm<420 else (0.4+0.6*(780-nm)/80 if nm>700 else 1)
    return (min(1,r*f),min(1,g*f),min(1,b*f))
fig = plt.figure(figsize=(13,6.2), dpi=200)
m = np.mean([o['de76'] for o in res])
# left: swatches, chromatic by hue, then neutrals light to dark
ax = fig.add_axes([0.01,0.03,0.53,0.86]); ax.set_xlim(0,6); ax.set_ylim(0,4); ax.invert_yaxis(); ax.axis('off')
neutral = [j for j in range(len(res)) if names[j].startswith(('white','neutral','black'))]
chrom = [j for j in range(len(res)) if j not in neutral]
hue = lambda j: (math.degrees(math.atan2(res[j]['lab_true'][2], res[j]['lab_true'][1])) - 10) % 360
order = sorted(chrom, key=hue) + sorted(neutral, key=lambda j: -res[j]['lab_true'][0])
for pos,i in enumerate(order):
    o = res[i]; r,c = divmod(pos,6); x,y = c+0.06, r+0.03
    ax.add_patch(Rectangle((x,y),0.44,0.62,color=o['rgb_true'],lw=0))
    ax.add_patch(Rectangle((x+0.44,y),0.44,0.62,color=o['rgb_sim'],lw=0))
    ax.add_patch(Rectangle((x,y),0.88,0.62,fill=False,ec='#cccccc',lw=0.5))
    ax.text(x+0.44,y+0.75,names[i].split(' (')[0].title(),ha='center',fontsize=8.5,color=TXT2)
    ax.text(x+0.44,y+0.91,'ΔE = %.1f'%o['de76'],ha='center',fontsize=9.5,color=TXT,fontweight='bold' if o['de76']>=10 else 'normal')
fig.text(0.275,0.912,'True Color (Left) vs. Simulated iDropper Reading (Right)  ·  Mean ΔE = %.1f'%m,ha='center',fontsize=12.5,fontweight='bold')
# right: the red patch's spectrum, and what the 11 bands see of it
k = names.index('red'); o = res[k]; Rk = R[k]
Rf = PchipInterpolator(wl,Rk)(fine); YMAX = 0.85
ax1 = fig.add_axes([0.62,0.56,0.36,0.33]); ax2 = fig.add_axes([0.62,0.09,0.36,0.33])
im = ax1.imshow(np.array([[wlrgb(w) for w in fine]]),extent=(380,780,0,YMAX),aspect='auto',origin='lower',zorder=1)
clip = PathPatch(Path(np.vstack([np.c_[fine,Rf],[[780,0],[380,0]]])),transform=ax1.transData,fc='none',ec='none'); ax1.add_patch(clip); im.set_clip_path(clip)
ax1.plot(fine,Rf,color=TXT,lw=1.5,zorder=2); ax1.set_xlim(380,780); ax1.set_xlabel('Wavelength (nm)')
x = np.arange(len(centers))
ax2.bar(x,o['s'],width=0.8,color=[wlrgb(c) for c in centers],edgecolor='white',lw=1)
ax2.set_xticks(x); ax2.set_xticklabels([str(int(c)) for c in centers],fontsize=8.5); ax2.set_xlabel('Channel Center (nm)')
for a,t in ((ax1,'Red Patch: Real Reflectance Spectrum'),(ax2,"Red Patch: iDropper's 11 Channels  (ΔE = %.1f)"%o['de76'])):
    a.set_ylim(0,YMAX); a.set_ylabel('Reflectance')
    for s in ['top','right']: a.spines[s].set_visible(False)
    a.grid(axis='y',color='#eeeeee'); a.set_axisbelow(True)
    a.set_title(t,fontsize=12.5,fontweight='bold',color=TXT,pad=10)
fig.savefig(out_png,facecolor='white')
