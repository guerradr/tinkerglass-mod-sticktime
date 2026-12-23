-- SBS eye containment: the right eye is drawn after the left, so any primitive it draws at
-- local x < 0 would spill into the left eye's half (the firmware clips at the framebuffer edge,
-- not at the eye's). Track 2 (Figure 8) has a large tarmac decal and ground grid lines that
-- extend off-screen to the left. In the menu the overlay darkens the whole 3D view, so the
-- un-darkened grid colour (Classic look gridF = RGB(76,130,58) = RGB565 0x4C07) must not appear
-- anywhere in the left half. Run with --size 1280x360 --ipd 0.08.
test("track", 2)
frames(290)
if err() ~= nil then error("game error: " .. tostring(err())) end
if state() ~= 1 then error("expected the main menu, got state " .. tostring(state())) end
shot("bleed")
local stray = 0
for y = 0, 359 do
  for x = 0, 639 do
    if pixel(x, y) == 0x4C07 then stray = stray + 1 end
  end
end
if stray > 0 then error("right-eye spill into the left half: " .. stray .. " un-darkened grid pixels") end
log("SBS eye containment ok (no un-darkened grid pixels in the left half)")
