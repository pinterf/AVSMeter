/*
  This file is part of AVSMeter, (c) 2026 pinterf.

  AVSMeter is free software. You can redistribute it and/or
  modify it under the terms of the GNU General Public License
  as published by the Free Software Foundation, either
  version 3 of the License, or any later version.

  AVSMeter is distributed in the hope that it will be useful
  but WITHOUT ANY WARRANTY and without the implied warranty
  of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
  See the GNU General Public License for more details.

  You should have received a copy of the GNU General Public License
  along with AVSMeter. If not, see <http://www.gnu.org/licenses/>.
*/


#if !defined(_PLATFORM_POSIX_FIND_LIBRARY_H)
#define _PLATFORM_POSIX_FIND_LIBRARY_H

#include <string>

namespace platform
{
  namespace posix
  {
    // Path of the library a name without '/' resolves to, searched like the loader does, preferring a
    // file with our own CPU; a name with '/' is returned if it exists. Empty if not found.
    std::string FindLibrary(const std::string &s_name);
  }
}

#endif //_PLATFORM_POSIX_FIND_LIBRARY_H
