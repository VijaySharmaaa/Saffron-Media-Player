--[[ This code is public domain (since it really isn't very interesting) ]]--

msg = [[
This is the `dummy' Saffron Lua interface module.
Please specify a Saffron Lua interface to load with the --lua-intf option.
Saffron Lua interface modules include: `cli' and `http'.
For example: saffron -I luaintf --lua-intf cli
You can also use the alternate syntax: saffron -I "luaintf{intf=cli}"
See share/lua/intf/README.txt for more information about lua interface modules.]]

for line in string.gmatch(msg,"([^\n]+)\n*") do
    vlc.msg.err(line)
end

vlc.misc.quit()
