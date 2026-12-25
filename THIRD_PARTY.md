# Third-party notices

## Lua 5.4.4

The default build uses Lua headers and imports the host's Lua runtime. This package leaves the interpreter and Lua runtime with the host. The following notice comes from the Lua 5.4.4 header.

Copyright (C) 1994-2022 Lua.org, PUC-Rio.

Permission is hereby granted, free of charge, to any person obtaining
a copy of this software and associated documentation files (the
"Software"), to deal in the Software without restriction, including
without limitation the rights to use, copy, modify, merge, publish,
distribute, sublicense, and/or sell copies of the Software, and to
permit persons to whom the Software is furnished to do so, subject to
the following conditions:

The above copyright notice and this permission notice shall be
included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.
IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY
CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,
TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE
SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

## Build tools

[FABGen](https://github.com/astrofra/FABGen/tree/bbfd5594a238b399068c6344d306e0ffca79116a), copyright 2018 Emmanuel Julien, generates the Lua extension. Its repository includes [license information](https://github.com/astrofra/FABGen/blob/bbfd5594a238b399068c6344d306e0ffca79116a/README.md#license). FABGen, Python and pyPEG2 stay on the build machine.

The tested MSVC build uses the Windows Universal CRT and the x64 Visual C++ runtime. The package does not bundle Microsoft's runtime binaries.
