DEC VT220
=========

This is a somewhat accurate emulation of a DEC VT220 terminal with fancy
graphics.

Special care was taken to create a visually appealing appearance which
explicitly tries to look very similar to a real VT220 instead of inventing
random "graphics effects" (more like "distortions") like certain other terminal
emulators with "fancy graphics" do.

There are some projects out there which try to emulate the original terminal
electronics using the original firmware from ROM chip dumps, but those
emulations are inherently limited to the poor performance of a real terminal.
This project here is a complete reimplementation of the VT220's behavior with
decent performance, without relying on slow microcontroller emulation.


Hardware Requirements
---------------------

For the desktop version of the VT220 emulator:
- Graphics card with OpenGL 3.2+

For the Raspberry Pi version of the VT220 emulator:
- GPU with OpenGL ES 3.1+


Build Requirements
------------------

- Linux with git, gcc and make
- glfw3
- glslang
- [bin2o](https://github.com/hackyourlife/bin2o)


Building
--------

Just run `make` to get the native binary. This will enable all debug logging,
assertions, and Address Sanitizer. If you want to get a release build without
any debug logging/assertions/ASAN, run `make NDEBUG=1` instead.


Archlinux Package
-----------------

A package for Archlinux is available under the name `vt220` in the separate
[packages](https://github.com/unknown-technologies/packages) repository.


Usage
-----

`vt220 -l` launches the VT220 in "local mode", that is, the RX and TX pin on
the virtual terminal is connected and everything you type is directly
displayed. This is useful if you want to manually design UI prototypes.

`vt220` without arguments starts the default shell,
`vt220 -s /path/to/the/binary` runs an arbitrary program in the VT220. The
`TERM` environment variable is set to `vt220` and if the `LANG` environment
variable is set to an UTF-8 locale, it is reset to `LANG=C` to avoid problems.

`vt220 -t host port` connects to the telnet server `host` at port `port`.

For more information, check out the vt220(1) man page in the `man`
subdirectory.


Keyboard
--------

A VT220 does not have all the keys you usually find on a PC keyboard and some
keys have a very different meaning. In particular, the function keys F1-F5 are
"local" keys which configure the terminal and have no associated sequence that
could be sent to the host.

The VT220 emulator uses the following map for local keys:
- F1 = hold screen
- F2 = print screen
- F3 = setup
- F4 = toggle fullscreen
- F5 = send BREAK (TELNET/TTY) / SIGINT (PTY)
- CTRL-F5 = send answerback message

In addition, ALT-F1 to ALT-F10 is interpreted as F11 to F20.


Completeness
------------

Feel free to test this emulator with
[vttest](https://invisible-island.net/vttest/) to see how good it is. It should
pass _all_ test cases which are applicable to a VT220 without a printer.

In addition, feel free to run the
[wraptest](https://github.com/mattiase/wraptest) to check auto-wrap behavior.
It should give you the exact results of a real VT220.

Additional test files are available
[here](http://artscene.textfiles.com/vt100/), including the
[torturet.vt](http://artscene.textfiles.com/vt100/torturet.vt) test case which
checks VT100 behavior.

Almost all features of the real VT220 are implemented already. The following
features are currently incomplete or differ from the real VT220:
- Printer support (missing character set behavior)
- NRCS (currently all NRCS can be selected regardless of DECNRCM / keyboard)
- DRCS (currently all parameters are ignored and hard character sets cannot be shadowed)

Audio output for keyclick / margin bell / warning bell is only implemented for
the Raspberry Pi version at the moment.

This VT220 emulator is implemented using the VT220 reference manual as well as
testing against a real VT220. If the emulator behaves differently than a real
VT220, even if it is just some edge case, it is a bug. Please report such bugs
with the necessary input and a photo of how the result should look like as well
as a short explanation of what is wrong, in case this is not directly obvious
from the input/photo.


Raspberry Pi Version
--------------------

An enhanced version for Raspberry Pi 4+ is implemented and carefully tested.
This implementation is useful to create dedicated "VT220 appliances" without
relying on X11 / Wayland. Instead, the graphics context is created via DRM/EGL
and keyboard events are directly handled via the appropriate /dev/input device.

An advanced "Connection Manager" supports configuration of local PTY sessions,
TTY sessions (RS232, UART) in case TTY lines are available, TELNET, and SSH
connections. This Connection Manager automatically shows a menu of available
connections in case no connection is marked as "autoconnect". By invoking a
disconnect sequence (SHIFT-F5) or pressing the DATA/TALK key (F4), you can
always enter the Connection Manager at any time.

Any hardware variant of the Raspberry Pi 4+ works, even the smallest 1GB
version is sufficient. The only hardware requirements are a keyboard and a
screen. If no keyboard is attached at startup, the "VT220 OK" screen will _not_
appear and instead a "keyboard error" is shown. If a session is marked as
"autoconnect" and does not require any authentication, the VT220 without
keyboard can still be used as a non-interactive display station. A keyboard can
be attached and detached at any time.

Ideally the screen has a resultion of 800x480 pixels, like the official
Raspberry Pi foundation
[7" touch display](https://www.raspberrypi.com/products/raspberry-pi-touch-display/).
Testing showed that a Raspberry Pi 4's GPU can easily handle a 800x480 screen,
but resolutions beyond 1280x1024 result in noticeable rendering latency.

Development happens on a Raspberry Pi 4 running
[ALARM](https://archlinuxarm.org/). 

To build the Raspberry Pi version, you need a Raspberry Pi 4+ with libdrm, EGL,
glslang, libssh, alsa-lib, and [bin2o](https://github.com/hackyourlife/bin2o).
GLFW is _not_ required nor used. Once the prerequisites are installed, run the
following command on the Raspberry Pi:

```
make -f Makefile.rpi -j4 NDEBUG=1
```

To run the VT220 emulator, the system user must have `audio`, `video`, and
`input` permissions. Without `audio` permission, the keyclick/margin
bell/warning bell will not work. Without `input` permission, the keyboard will
not work. Without `video` permission, the VT220 will not start at all. In
addition, the system user should have access to TTY lines (typically this is
handled via the `uucp` group) in case you want to use RS232 sessions.

If you want to use the PTY session in the Connection Manager, the helper
program `suid-helper` should be installed as setuid binary `vt220-agetty`. This
program takes no arguments and directly launches `agetty` with a fixed set of
parameters to allow logging in as any user using username/password, as if you
just logged in to a serial console on the local machine. Since the parameters
passed to `agetty` are fixed at compile time, the setuid helper is safe and
cannot be used for privilege escalation attacks. Without the setuid helper, the
VT220 will try to execute `agetty` but this will most likely fail since `login`
(which is eventually started by `agetty`) typically needs root permissions to
create a new user session. In that case, `agetty` will ask for a username but
exit before the password prompt appears.

**WARNING**: _NEVER_ build the suid-helper without the `NDEBUG=1` build option,
otherwise it will have Address Sanitizer enabled which must _NEVER_ be part of
a setuid binary!

**IMPORTANT**: the VT220 emulator takes exclusive control of the keyboard
device which means you have _no_ way to exit the VT220 emulator once it is
running. This is intended behavior, since the Raspberry Pi version is meant to
be used as the only application running on an "appliance" built around the
Raspberry Pi, with the VT220 emulator started as a system service. The intended
method to stop the VT220 emulator is by sending a SIGINT or SIGTERM signal to
the process, typically from a service manager like systemd.

A package for ALARM is available under the name `vt220-rpi` in the separate
[packages](https://github.com/unknown-technologies/packages) repository. When
using this package, you only have to enable the `vt220` service to turn the
Raspberry Pi into a VT220 appliance.

Note that the Raspberry Pi version _can_ be build for PC too: in that case, the
PC must not run any graphics stack like X11 / Wayland because the VT220
emulator needs direct access to the graphics hardware. This was successfully
tested on an ArchISO live system running on a ThinkPad T14 Gen5.


Windows Version
---------------

There is a mostly untested Windows version which only supports loopback mode,
the TELNET client, and the SSH client. Since Windows lacks a sane equivalent to
a PTY, you _cannot_ run any Windows console programs within this VT220.

The SSH client in this Windows version uses the same code as the Connection
Manager on the Raspberry Pi, but there is no mechanism implemented for the
Windows version to store hostkeys of remote hosts or to provide a private key
for authentication. As a result, _every_ SSH connection attempt will ask you to
check the host key, and only password authentication is available.

To build this Windows version, you need mingw-w64, mingw-w64-glfw,
mingw-w64-openssl, mingw-w64-zlib, and mingw-w64-libssh. Once all dependencies
are installed, you can run the following command to build the VT220 binary:

```
make -f Makefile.win32 NDEBUG=1
```


Documentation
-------------

The `man` subdirectory contains manual pages for the Linux version of the VT220
emulator as well as translations of the original VT220 Owner's Manual, VT220
Programmer Reference Manual, and the VT220 Programmer Pocket Guide. The
original VT220 manuals were manually translated from scans of the hardcopy
manuals, with various spelling/grammar errors and consistency issues fixed.
Only the pictures which cannot be represented in a man-page are missing. Many
of the fixes are annotated as comments in the man sources.


Screenshots
-----------

vim in a screen session with green phosphor:

![VIM in a screen session](https://raw.githubusercontent.com/unknown-technologies/vt220/refs/heads/master/doc/vt220-vim.png)

setup screen with amber phosphor:

![Setup screen](https://raw.githubusercontent.com/unknown-technologies/vt220/refs/heads/master/doc/vt220-setup.png)
