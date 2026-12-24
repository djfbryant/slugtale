-- The dictation key for the Blood slugtale daemon. For Omarchy's Lua config:
-- paste into ~/.config/hypr/bindings.lua.
--
-- F9 is only a suggestion. CTRL + grave already runs omarchy-dictation on this machine; to take
-- that key over instead, remove its o.bind_hold line first (two dictation apps on one key would
-- both record).
-- What the key does (hold to talk, press to toggle, voice activated) is a Slugtale setting.
local slugtale = os.getenv("HOME") .. "/.local/bin/slugtale"

o.bind_hold("F9", "Slugtale: start dictation", slugtale .. " key down", "Slugtale: stop dictation", slugtale .. " key up")

-- Optional: start the daemon with the session. Running it by hand in a terminal shows its log.
-- hl.on("hyprland.start", function() hl.exec_cmd(slugtale .. " daemon") end)

-- The settings window (`slugtale settings`) floats instead of being tiled.
o.window("^slugtale$", { float = true, center = true, size = { 640, 560 } })
