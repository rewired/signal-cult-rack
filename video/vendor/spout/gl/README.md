# SpoutGL source

[Spout 2.007.018](https://github.com/leadedge/Spout2/tree/2.007.018/SPOUTSDK/SpoutGL), BSD 2-Clause, via [Theia f422a54](https://github.com/jayhill90/Theia/tree/f422a54/third_party/spout). Theia normalized the case of GL/gl.h includes. This copy uses the Spout class for both directions, excludes the separate SpoutSender wrapper from the build, keeps SpoutUtils symbols private to the plugin, and falls back to mmsystem.h on older MinGW. Two Windows-1252 comments in SpoutCopy.cpp were converted to UTF-8. Log path examples in comments use %APPDATA%. The original source notices and LICENSE accompany this copy.

The DLL and header one directory up are the independent endpoints used by tests/spout_host.cpp. The plugin does not link or load them.
