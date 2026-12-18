# SKY130 extraction for tgate_sky130

The decks that produce the constants in config/technology/tgate_sky130.json,
on the SkyWater SKY130 open PDK (sky130_fd_pr, tt corner, 1.8 V), at the
sizing the tgate cell uses: nfet w=1.0 um, pfet w=2.0 um, l=0.15 um.

    ngspice -b extract.sp    c_dev_ff (2.16), c_diff_ff (0.86)
    ngspice -b ron_dc.sp     on resistance across the swing; mean 3.2 kohm

c_out_ff (1.68) is the liberty D-pin capacitance of
sky130_fd_sc_hd__dfxtp_1, a primary output feeding a pipeline register.

sky130ize.py turns a --spice-gen deck into a measurement deck: it swaps the
stub models for the sky130 devices above, puts c_out on both rails of every
primary output, rescales the power-clock ramp, and measures the energy the
four clock sources deliver over the steady cycles.

    python3 sky130ize.py c432.sp c432_10ns.sp 10 2 1.68

The decks expect the PDK at ~/.ciel/sky130A (installed with `ciel`); edit
the .lib line for another location. Tested with ngspice 42.

Measured against the model with this file (cv2_cycle_pJ vs twice the
up-ramp energy): c17 0.1335 vs 0.1302 pJ, c432 6.10 vs 6.02 pJ.
