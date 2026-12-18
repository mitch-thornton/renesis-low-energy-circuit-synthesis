"""Turn a RENESIS --spice-gen deck into a sky130 measurement deck.

Replaces the stub models and the RNS_TG subcircuit with sky130_fd_pr devices
(nfet w=1.0, pfet w=2.0, l=0.15 um, the sizing the technology file was
extracted at), puts c_out on both rails of every primary output (the model
bills it; the generated deck has no output load), rescales the power-clock
ramp, and measures, over the steady cycles:

  e_diss  net energy the four power-clock sources deliver (dissipated)
  e_up    energy they deliver while ramping up (what is stored, plus loss)

usage: sky130ize.py in.sp out.sp ramp_ns n_cycles c_out_fF
"""
import re, sys
src, dst, ramp_ns, ncyc, cout = sys.argv[1], sys.argv[2], float(sys.argv[3]), int(sys.argv[4]), float(sys.argv[5])
s = open(src).read()
k = ramp_ns / 10.0                       # generated decks use 10 ns ramps
s = re.sub(r'\.model NSTUB.*\n', '', s)
s = re.sub(r'\.model PSTUB.*\n', '', s)
s = s.replace('MN a t b 0    NSTUB W=2u  L=0.18u', 'XMN a t b 0 sky130_fd_pr__nfet_01v8 w=1.0 l=0.15')
s = s.replace('MP a f b VDDB PSTUB W=4u  L=0.18u', 'XMP a f b VDDB sky130_fd_pr__pfet_01v8 w=2.0 l=0.15')
s = s.replace('* transmission gate', '.lib /root/.ciel/sky130A/libs.tech/ngspice/sky130.lib.spice tt\n* transmission gate', 1)
period = 40.0 * k
def phase(i):
    # rise at 10i, hold, fall, low; period 40, offset 10 per phase (scaled)
    pts = ['0 0']
    for c in range(ncyc + 2):
        t0 = (c * 40 + i * 10) * k
        pts += ([] if t0 == 0 else [f'{t0:.4g}n 0']) + [ f'{t0 + 10*k:.4g}n 1.8', f'{t0 + 20*k:.4g}n 1.8', f'{t0 + 30*k:.4g}n 0']
    return 'PWL(' + ' '.join(pts) + ')'
for i in range(4):
    s = re.sub(rf'^VPHI{i} PHI{i} 0 PWL\(.*\)$', f'VPHI{i} PHI{i} 0 {phase(i)}', s, flags=re.M)
po = re.search(r'^\* primary outputs: (.*)$', s, flags=re.M).group(1).split()
outs = [r for pair in po for r in pair.split('/')]
loads = '\n'.join(f'CL_{n} {n} 0 {cout}f' for n in outs)
t_end = (ncyc + 2) * period
t_a, t_b = 2 * period, (ncyc + 2) * period
meas = f"""{loads}
.option rshunt=1e12 method=gear reltol=0.003
.tran {ramp_ns/100:.4g}n {t_end:.4g}n
.control
run
let p = v(PHI0)*i(VPHI0) + v(PHI1)*i(VPHI1) + v(PHI2)*i(VPHI2) + v(PHI3)*i(VPHI3)
meas tran ediss integ p from={t_a:.4g}n to={t_b:.4g}n
let pin = (p lt 0) * p
meas tran eup integ pin from={t_a:.4g}n to={t_b:.4g}n
let ed = -ediss/{ncyc}
let eu = -eup/{ncyc}
echo RESULT e_diss_per_cycle $&ed e_up_per_cycle $&eu
quit
.endc
.end
"""
s = re.sub(r'^\.tran .*$', '', s, flags=re.M)
s = re.sub(r'^\.control.*?^\.end\s*$', '', s, flags=re.M | re.S)
s = s.rstrip() + '\n' + meas
open(dst, 'w').write(s)
