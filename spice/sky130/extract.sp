* Extract transmission-gate parameters from sky130 devices, the sizing used
* throughout: nfet w=1.0, pfet w=2.0, l=0.15, 1.8 V.
.lib /root/.ciel/sky130A/libs.tech/ngspice/sky130.lib.spice tt
.param VDD=1.8
VDDB VPWR 0 1.8
VSSB VGND 0 0

* (1) gate capacitance of one TG control pair: the T rail drives the nfet gate,
* the F rail the pfet gate. Source and drain held at mid-rail. Charge each gate
* through a 0-to-VDD ramp and integrate the current: C = Q / V.
XNg sd1 gN sd1 VGND sky130_fd_pr__nfet_01v8 w=1.0 l=0.15
XPg sd1 gP sd1 VPWR sky130_fd_pr__pfet_01v8 w=2.0 l=0.15
Vsd1 sd1 0 0.9
VgN gN 0 PWL(0 0 1n 0 2n 1.8)
VgP gP 0 PWL(0 1.8 1n 1.8 2n 0)

* (2) on resistance at mid-rail: TG fully on, 50 mV across it, centred at 0.9 V
XNr a2 tN b2 VGND sky130_fd_pr__nfet_01v8 w=1.0 l=0.15
XPr a2 tP b2 VPWR sky130_fd_pr__pfet_01v8 w=2.0 l=0.15
VtN tN 0 1.8
VtP tP 0 0
Va2 a2 0 0.925
Vb2 b2 0 0.875

* (3) diffusion capacitance one TG adds to the node it connects to: TG off,
* one terminal ramped 0 to VDD, the other at 0, integrate the charge.
XNd d3 oN s3 VGND sky130_fd_pr__nfet_01v8 w=1.0 l=0.15
XPd d3 oP s3 VPWR sky130_fd_pr__pfet_01v8 w=2.0 l=0.15
VoN oN 0 0
VoP oP 0 1.8
Vs3 s3 0 0
Vd3 d3 0 PWL(0 0 1n 0 2n 1.8)

.tran 1p 3n
.control
run
meas tran qgn integ i(VgN) from=0.5n to=2.5n
meas tran qgp integ i(VgP) from=0.5n to=2.5n
let cgate = (abs(qgn)+abs(qgp))/1.8
let ron = 0.05/abs(i(Va2)[100])
meas tran qd integ i(Vd3) from=0.5n to=2.5n
let cdiff = abs(qd)/1.8
echo RESULT c_gate_pair_fF $&cgate
echo RESULT r_on_ohm $&ron
echo RESULT c_diff_per_tg_node_fF $&cdiff
quit
.endc
.end
