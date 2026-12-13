# CryoFix TODO

## Engine stability

- [ ] Reproduce a game crash and identify the failing module and call site before changing engine behavior.
- [ ] Track address-space pressure and fragmentation during level changes and repeated save loads.
- [ ] Compare the active PhysX runtime and behavior with hardware, CPU and fluid settings.

## Physics and animation

- [ ] **PhysX stall recovery** — Carry lost simulation time forward in a bounded queue. Test recovery after 65–160 ms stalls and clear pending time on pauses, loads and timing mode changes.
- [ ] **BIOS32 underwater movement** — Measure vertical movement of creature 112 in `z3_shake_pos_a` at 30, 60 and 120 FPS. Verify the intended displacement before replacing the fixed three-unit step with elapsed-time movement.
- [ ] **Physics interpolation** — Prototype render-only position and rotation interpolation for moving props. Check for judder and added visual delay above 60 FPS. Keep collision, player and camera transforms unchanged.
