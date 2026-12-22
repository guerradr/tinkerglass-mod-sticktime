-- Smoke test of the ported host with the bundled StickTime game (headless, virtual time).
frames(30)
if err() ~= nil then error("game error: " .. tostring(err())) end
if state() ~= 1 then error("expected the main menu, got state " .. tostring(state())) end
key("next")
frames(2)
key("enter")
frames(3)
shot("menu")
local s = stats()
if (s.frames or 0) < 30 then error("frames did not advance") end
if (s.lua_kb or 0) < 100 then error("Lua state too small: " .. tostring(s.lua_kb)) end
if err() ~= nil then error("game error after keys: " .. tostring(err())) end
