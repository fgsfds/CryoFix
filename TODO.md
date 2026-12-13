# CryoFix TODO

## Engine stability

- [ ] Reproduce a game crash and identify the failing module and call site before changing engine behavior. Fix the root cause and retest the failing scene.
- [ ] Track address-space pressure and fragmentation during level changes and repeated save loads. Compare allocation failures with and without LAA.
- [ ] Compare the active PhysX runtime and behavior with hardware, CPU and fluid settings. Check for crashes near water with fluids enabled and disabled.
- [ ] Investigate loading freezes. Measure time spent on asset loading and check when the window stops processing messages.

## Physics and animation

- [ ] **PhysX stall recovery** — Carry lost simulation time forward in a bounded queue. Test recovery after 65–160 ms stalls and clear pending time on pauses, loads and timing mode changes.
- [ ] **BIOS32 underwater movement** — Measure vertical movement of creature 112 in `z3_shake_pos_a` at 30, 60 and 120 FPS. Verify the intended displacement before replacing the fixed three-unit step with elapsed-time movement.
- [ ] **Physics interpolation** — Prototype optional render-only position and rotation interpolation for moving props. Check for judder and added visual delay above 60 FPS. Keep collision, player and camera transforms unchanged.
- [ ] Compare camera shake amplitude and duration at 30, 60, 120 and 240 FPS.
- [ ] Check for skipped or repeated animation events at high FPS and during frame stalls.
- [ ] Measure flashlight flicker frequency across frame rates during the final second of the effect.

## Frame rate and input

- [ ] Compare camera rotation for identical raw mouse movement at 60, 120 and 240 FPS with gameplay sensitivity held constant.
- [ ] Verify foreground raw mouse input on `Cryostasis_laa.exe` and `cryostasis_gog.exe` with DX9 and DX10. Check that input resumes after Alt+Tab.
- [ ] Test simulation speed above 1,000 FPS with the limiter disabled. Check the effect of the 1 ms minimum timestep at normal speed and in slow motion.

## Compatibility and playtesting

- [ ] Reproduce excessive FOV in older saves and check for double correction without overwriting stored camera angles.
- [ ] Investigate preserving surround sound when switching the default audio device. Automatic switching currently uses stereo.
- [ ] Run a full campaign playthrough and track crashes, progression blockers and save/load issues by level, executable and renderer.
