-- Stereo (SBS) game-patch gate (sticktime mod): the left and right halves are two eyes of the
-- same per-eye layout. Run with --size 1280x360 --ipd 0.08 (stereo, 640x360 per eye) and with
-- --size 640x360 (mono, same layout).
local W, H = size()
local stereo = W == 2 * H * 16 / 9 or W == 1280
if W == 1280 and H == 360 then stereo = true end
if W == 640 and H == 360 then stereo = false end
if W ~= 1280 and W ~= 640 then error("unexpected size " .. W .. "x" .. H) end
frames(30)
if err() ~= nil then error("game error: " .. tostring(err())) end
if state() ~= 1 then error("expected the main menu, got " .. tostring(state())) end
shot(stereo and "menu_stereo" or "menu_mono")

local function halfdiff(y0, y1, x0, x1, step)
  local n, diff = 0, 0
  for y = y0, y1, step or 7 do
    for x = x0, x1, step or 7 do
      n = n + 1
      if pixel(x, y) ~= pixel(x + W / 2, y) then diff = diff + 1 end
    end
  end
  return diff, n
end

if stereo then
  local diff, n = halfdiff(0, H - 1, 0, W / 2 - 1)
  if diff == 0 then error("stereo menu halves are identical: no parallax") end
  log("menu halves differ", diff, "of", n)
end

-- fly: start a race, wait for GO, park the drone at its start looking down the course
local px, py, pz, vx, vy, vz, fx, fy, fz = test("get")
local yaw = math.deg(math.atan2(fx, fz))
test("start", 1)
frames(190)
if state() ~= 4 then error("expected FLY state, got " .. tostring(state())) end
test("pose", px, py, pz, yaw, 0, 0)
frames(1)
test("pose", px, py, pz, yaw, 0, 0)
frames(1)
test("pose", px, py, pz, yaw, 0, 0)
frames(1)
shot(stereo and "fly_stereo" or "fly_mono")
if stereo then
  local diff, n = halfdiff(0, H - 1, 0, W / 2 - 1)
  if diff == 0 then error("stereo fly halves are identical: no parallax") end
  log("fly halves differ", diff, "of", n)
  if os.getenv("STICKTIME_ZERO_IPD") == "1" then
    -- near-zero eye baseline: the top strip is HUD (LAP, timer, pause, BEST, minimap) over plain
    -- sky, so both eyes must draw those glyphs and boxes at exactly the same pixel positions
    local hd, hn = halfdiff(0, 96, 0, W / 2 - 1, 1)
    if hd ~= 0 then error("HUD pixels differ between eyes at near-zero IPD: " .. hd .. " of " .. hn) end
    log("HUD zero-disparity: top", 97, "rows identical in both eyes")
  end
end
local s = stats()
if (s.frames or 0) < 200 then error("frames did not advance") end
if err() ~= nil then error("game error after the run: " .. tostring(err())) end
