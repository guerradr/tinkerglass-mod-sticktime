-- Resolution / layout gate for the sticktime mod: boot to the menu, start a race, park at the
-- start and capture both screens at whatever --size the sim was given (640x360, 960x540,
-- 1280x720; or 1280x360 with --ipd for stereo, see scenario_stereo.lua for the stereo checks).
local W, H = size()
frames(30)
if err() ~= nil then error("game error: " .. tostring(err())) end
if state() ~= 1 then error("expected the main menu, got " .. tostring(state())) end
shot("menu")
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
shot("fly")
local s = stats()
if (s.frames or 0) < 200 then error("frames did not advance") end
if err() ~= nil then error("game error after the run: " .. tostring(err())) end
log("layout", W .. "x" .. H)
