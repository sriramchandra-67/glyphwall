-- Optional Hyprland Lua example. The executable must be on PATH.
hl.on("hyprland.start", function()
    hl.exec_cmd("glyphfall daemon")
end)
hl.bind("SUPER + ALT + Right", hl.dsp.exec_cmd("glyphfall next"))
hl.bind("SUPER + ALT + Left", hl.dsp.exec_cmd("glyphfall prev"))
hl.bind("SUPER + ALT + P", hl.dsp.exec_cmd("glyphfall toggle"))
