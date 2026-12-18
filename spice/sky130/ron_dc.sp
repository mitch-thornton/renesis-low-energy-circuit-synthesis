* on resistance across the rail, DC, to check the transient figure and see the shape
.lib /root/.ciel/sky130A/libs.tech/ngspice/sky130.lib.spice tt
VDDB VPWR 0 1.8
VSSB VGND 0 0
XN a tN b VGND sky130_fd_pr__nfet_01v8 w=1.0 l=0.15
XP a tP b VPWR sky130_fd_pr__pfet_01v8 w=2.0 l=0.15
VtN tN 0 1.8
VtP tP 0 0
Vb b 0 0.9
Va a b 0.02
.dc Vb 0.1 1.7 0.2
.control
run
let r = 0.02/abs(i(Va))
print v(b) r
quit
.endc
.end
