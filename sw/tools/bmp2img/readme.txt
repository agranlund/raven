BMP -> 8bpp XIMG converter
For generating Thing desktop wallpaper

usage: bmp2img [options] <in.bmp>
  -o <file>  output file (default <in>.img)
  -p <file>  optional palette file (nvdi.pal or nova_col.inf)
  -r <n>     first allowed palette index, 16-254 (default 16)
  -d <n>     dither matrix size 2, 4 or 8 (default 4)
  -s <n>     dither strength percent, 0-100 (default 100)

Converts 24/32bit uncompressed bmp to 8-plane ximg for use as Thing desktop background.
Ordered dithering to standard nvdi palette or optional input palette.

---------------------------------------------------------------------------

This file is free software  you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation  either version 2, or (at your option)
any later version.

This file is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY  without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program  if not, write to the Free Software
Foundation, Inc., 675 Mass Ave, Cambridge, MA 02139, USA.
