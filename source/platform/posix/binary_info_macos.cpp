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


// macOS: Mach-O libraries (thin, or universal "fat" files with one slice per CPU).
// The Linux counterpart is binary_info_posix.cpp (ELF).

#include "platform/binary_info.h"
#include "platform/file_info.h"
#include "platform/posix/find_library_posix.h"
#include "platform/posix/last_error_posix.h"

#include <cerrno>
#include <climits>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>


namespace
{
  // From <mach-o/loader.h>, <mach-o/fat.h>, <mach-o/nlist.h>, <mach/machine.h>; spelled out so that
  // the parser does not depend on the SDK's headers.
  constexpr uint32_t kMhMagic     = 0xFEEDFACE; // 32 bit, native byte order
  constexpr uint32_t kMhMagic64   = 0xFEEDFACF; // 64 bit
  constexpr uint32_t kFatMagic    = 0xCAFEBABE; // universal, big-endian header
  constexpr uint32_t kFatMagic64  = 0xCAFEBABF; // universal with 64 bit offsets

  constexpr int32_t kCpuArch64   = 0x01000000;
  constexpr int32_t kCpuTypeX86  = 7;
  constexpr int32_t kCpuTypeArm  = 12;
  constexpr int32_t kCpuTypePpc  = 18;

  constexpr uint32_t kLcReqDyld        = 0x80000000;
  constexpr uint32_t kLcSymtab         = 0x2;
  constexpr uint32_t kLcLoadDylib      = 0xC;
  constexpr uint32_t kLcLazyLoadDylib  = 0x20;
  constexpr uint32_t kLcLoadWeakDylib  = 0x18 | kLcReqDyld;
  constexpr uint32_t kLcReexportDylib  = 0x1F | kLcReqDyld;
  constexpr uint32_t kLcLoadUpwardDylib = 0x23 | kLcReqDyld;
  constexpr uint32_t kLcRpath          = 0x1C | kLcReqDyld;

  constexpr uint8_t kNStab = 0xE0;
  constexpr uint8_t kNPext = 0x10;
  constexpr uint8_t kNType = 0x0E;
  constexpr uint8_t kNExt  = 0x01;
  constexpr uint8_t kNUndf = 0x0;


  class MappedFile
  {
  public:
    ~MappedFile()
    {
      if (pData)
        munmap((void *)pData, nSize);
    }

    bool Open(const std::string &s_path)
    {
      int fd = open(s_path.c_str(), O_RDONLY | O_CLOEXEC);
      if (fd < 0)
        return false;

      struct stat st;
      bool bOk = false;
      if (fstat(fd, &st) == 0)
      {
        if (!S_ISREG(st.st_mode) || st.st_size == 0)
          errno = ENOEXEC;
        else
        {
          void *p = mmap(nullptr, (size_t)st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
          bOk = (p != MAP_FAILED);
          if (bOk)
          {
            pData = (const uint8_t *)p;
            nSize = (size_t)st.st_size;
          }
        }
      }

      int iErrno = errno;
      close(fd);
      errno = iErrno;
      return bOk;
    }

    const uint8_t *pData = nullptr;
    size_t         nSize = 0;
  };


  uint32_t Le32(const uint8_t *p) { uint32_t u; memcpy(&u, p, 4); return u; } // Macs are little-endian
  uint32_t Be32(const uint8_t *p) { return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3]; }
  uint64_t Be64(const uint8_t *p) { return ((uint64_t)Be32(p) << 32) | Be32(p + 4); }


  int32_t OwnCpuType()
  {
#if defined(__aarch64__)
    return kCpuTypeArm | kCpuArch64;
#elif defined(__x86_64__)
    return kCpuTypeX86 | kCpuArch64;
#elif defined(__i386__)
    return kCpuTypeX86;
#else
    return 0;
#endif
  }


  // Named like kArchName (common.h)
  std::string MachineName(int32_t i_cputype)
  {
    switch (i_cputype)
    {
      case kCpuTypeX86 | kCpuArch64: return "x64";
      case kCpuTypeX86:              return "x86";
      case kCpuTypeArm | kCpuArch64: return "aarch64";
      case kCpuTypeArm:              return "arm";
      case kCpuTypePpc:              return "ppc";
      case kCpuTypePpc | kCpuArch64: return "ppc64";
    }
    return "cputype " + std::to_string(i_cputype);
  }


  struct Slice
  {
    int32_t cputype = 0;
    size_t  offset = 0;
    size_t  size = 0;
  };


  // The architectures of a file: one for a thin Mach-O, one per slice for a universal one.
  // p, n: the start of the file (at least the headers); n_file: the size of the whole file.
  bool ReadSlices(const uint8_t *p, size_t n, size_t n_file, std::vector<Slice> &v_slices)
  {
    v_slices.clear();
    if (n < 8)
      return false;

    uint32_t uMagicBe = Be32(p);
    if (uMagicBe == kFatMagic || uMagicBe == kFatMagic64)
    {
      bool b64 = (uMagicBe == kFatMagic64);
      size_t nEntry = b64 ? 32 : 20;
      uint32_t nArch = Be32(p + 4);
      // Java class files share the 0xCAFEBABE magic; their "count" is a version number >= 45
      if (nArch == 0 || nArch > 32 || 8 + (size_t)nArch * nEntry > n)
        return false;
      for (uint32_t i = 0; i < nArch; i++)
      {
        const uint8_t *pe = p + 8 + (size_t)i * nEntry;
        Slice s;
        s.cputype = (int32_t)Be32(pe);
        uint64_t uOffset = b64 ? Be64(pe + 8) : Be32(pe + 8);
        uint64_t uSize = b64 ? Be64(pe + 16) : Be32(pe + 12);
        if (uOffset > n_file || uSize > n_file - uOffset)
          return false;
        s.offset = (size_t)uOffset;
        s.size = (size_t)uSize;
        v_slices.push_back(s);
      }
      return true;
    }

    uint32_t uMagic = Le32(p);
    if ((uMagic != kMhMagic && uMagic != kMhMagic64) || n < 28)
      return false;

    Slice s;
    s.cputype = (int32_t)Le32(p + 4);
    s.offset = 0;
    s.size = n_file;
    v_slices.push_back(s);
    return true;
  }


  bool ReadSlicesFromFile(const std::string &s_path, std::vector<Slice> &v_slices)
  {
    struct stat st;
    if (stat(s_path.c_str(), &st) != 0 || !S_ISREG(st.st_mode))
      return false;

    // the fat header with up to 32 entries of 32 bytes
    uint8_t header[8 + 32 * 32] = {};
    std::ifstream file(s_path, std::ios::binary);
    if (!file)
      return false;

    file.read((char *)header, sizeof(header));
    return ReadSlices(header, (size_t)file.gcount(), (size_t)st.st_size, v_slices);
  }


  // The slice the loader would pick: our own CPU, else (for error messages) the first one
  const Slice *PickSlice(const std::vector<Slice> &v_slices)
  {
    for (const Slice &s : v_slices)
      if (s.cputype == OwnCpuType())
        return &s;
    return v_slices.empty() ? nullptr : &v_slices[0];
  }


  std::string Directory(const std::string &s_path)
  {
    size_t nPos = s_path.rfind('/');
    return (nPos == std::string::npos) ? std::string(".") : s_path.substr(0, nPos);
  }


  bool FileExistsHere(const std::string &s_path)
  {
    return access(s_path.c_str(), F_OK) == 0;
  }


  // A dependency as the loader resolves it: "@loader_path/x" from the library's folder, "@rpath/x"
  // through the library's LC_RPATH entries, "@executable_path/x" from AVSMeter's folder. Unresolvable
  // names, and absolute paths (system libraries live in the dyld shared cache, not as files), stay as they are.
  std::string ResolveDependency(const std::string &s_name, const std::string &s_loader_dir, const std::vector<std::string> &v_rpaths)
  {
    auto Expand = [&](const std::string &s) -> std::string
    {
      static const std::string sLoader = "@loader_path", sExe = "@executable_path";
      if (s.compare(0, sLoader.size(), sLoader) == 0)
        return s_loader_dir + s.substr(sLoader.size());
      if (s.compare(0, sExe.size(), sExe) == 0)
        return Directory(platform::ExecutablePath()) + s.substr(sExe.size());
      return s;
    };

    static const std::string sRpath = "@rpath/";
    if (s_name.compare(0, sRpath.size(), sRpath) == 0)
    {
      for (const std::string &sRp : v_rpaths)
      {
        std::string sPath = Expand(sRp) + "/" + s_name.substr(sRpath.size());
        if (FileExistsHere(sPath))
          return sPath;
      }
      return s_name;
    }

    std::string sPath = Expand(s_name);
    return (sPath != s_name && FileExistsHere(sPath)) ? sPath : s_name;
  }


  bool ParseMachO(const uint8_t *p, size_t n, const std::string &s_path, platform::BinaryInfo &info)
  {
    if (n < 28)
      return false;
    uint32_t uMagic = Le32(p);
    bool b64 = (uMagic == kMhMagic64);
    if (!b64 && uMagic != kMhMagic)
      return false;

    size_t nHeader = b64 ? 32 : 28;
    uint32_t nCmds = Le32(p + 16);
    uint32_t uSizeOfCmds = Le32(p + 20);
    if (nHeader + (size_t)uSizeOfCmds > n)
      return false;

    std::vector<std::string> vDylibs, vRpaths;
    size_t nPos = nHeader;
    const size_t nEnd = nHeader + uSizeOfCmds;
    for (uint32_t i = 0; i < nCmds; i++)
    {
      if (nPos + 8 > nEnd)
        return false;
      uint32_t uCmd = Le32(p + nPos);
      uint32_t uCmdSize = Le32(p + nPos + 4);
      if (uCmdSize < 8 || nPos + uCmdSize > nEnd)
        return false;
      const uint8_t *pc = p + nPos;

      // the string of a dylib or rpath command: offset at +8, NUL-terminated within the command
      auto CmdString = [&]() -> std::string
      {
        if (uCmdSize < 12)
          return std::string();
        uint32_t uOff = Le32(pc + 8);
        if (uOff >= uCmdSize)
          return std::string();
        return std::string((const char *)pc + uOff, strnlen((const char *)pc + uOff, uCmdSize - uOff));
      };

      switch (uCmd)
      {
        case kLcLoadDylib:
        case kLcLazyLoadDylib:
        case kLcLoadWeakDylib:
        case kLcReexportDylib:
        case kLcLoadUpwardDylib:
          vDylibs.push_back(CmdString());
          break;
        case kLcRpath:
          vRpaths.push_back(CmdString());
          break;
        case kLcSymtab:
        {
          if (uCmdSize < 24)
            return false;
          uint32_t uSymOff = Le32(pc + 8), nSyms = Le32(pc + 12), uStrOff = Le32(pc + 16), uStrSize = Le32(pc + 20);
          size_t nSym = b64 ? 16 : 12;
          if ((size_t)uSymOff + (size_t)nSyms * nSym > n || (size_t)uStrOff + uStrSize > n)
            return false;
          for (uint32_t j = 0; j < nSyms; j++)
          {
            const uint8_t *ps = p + uSymOff + (size_t)j * nSym;
            uint32_t uStrx = Le32(ps);
            uint8_t uType = ps[4];
            // exported: external, defined, not private extern, not a debug entry
            if ((uType & kNStab) || (uType & kNPext) || !(uType & kNExt) || ((uType & kNType) == kNUndf))
              continue;
            if (uStrx == 0 || uStrx >= uStrSize)
              continue;
            const char *psz = (const char *)p + uStrOff + uStrx;
            std::string sName(psz, strnlen(psz, uStrSize - uStrx));
            if (!sName.empty() && sName[0] == '_') // C names carry a leading underscore
              sName.erase(0, 1);
            if (!sName.empty())
              info.exports.push_back(sName);
          }
          break;
        }
      }
      nPos += uCmdSize;
    }

    const std::string sDir = Directory(s_path);
    for (const std::string &sDylib : vDylibs)
      if (!sDylib.empty())
        info.imports.push_back(ResolveDependency(sDylib, sDir, vRpaths));

    info.is64Bit = b64;
    return true;
  }


  void AddDirs(std::vector<std::string> &v_dirs, const char *psz_list)
  {
    if (!psz_list)
      return;
    std::string sDirs = psz_list;
    size_t nPos = 0;
    for (;;)
    {
      size_t nEnd = sDirs.find(':', nPos);
      std::string sDir = sDirs.substr(nPos, nEnd - nPos);
      if (!sDir.empty())
        v_dirs.push_back(sDir);
      if (nEnd == std::string::npos)
        break;
      nPos = nEnd + 1;
    }
  }
}


// dlopen(3) for a leaf name: DYLD_LIBRARY_PATH, then DYLD_FALLBACK_LIBRARY_PATH or its default
// ($HOME/lib, /usr/local/lib, /usr/lib). Homebrew's /opt/homebrew/lib (Apple silicon) is added at the end:
// the AviSynth+ packages install into /usr/local, a Homebrew or self-built one may be there.
// AVSMeter loads the file found here by its full path (LoadLib), so inspection and loading agree.
// Files without a slice for our CPU are skipped like the loader does; if only such exist, the first
// one is returned so the caller can report the mismatch.
std::string platform::posix::FindLibrary(const std::string &s_name)
{
  if (s_name.find('/') != std::string::npos)
    return FileExistsHere(s_name) ? s_name : std::string();

  std::vector<std::string> vDirs;
  AddDirs(vDirs, getenv("DYLD_LIBRARY_PATH"));
  if (const char *pszFallback = getenv("DYLD_FALLBACK_LIBRARY_PATH"))
    AddDirs(vDirs, pszFallback);
  else
  {
    if (const char *pszHome = getenv("HOME"))
      vDirs.push_back(std::string(pszHome) + "/lib");
    vDirs.push_back("/usr/local/lib");
    vDirs.push_back("/usr/lib");
  }
  vDirs.push_back("/opt/homebrew/lib");

  std::string sFallback;
  for (const std::string &sDir : vDirs)
  {
    std::string sPath = sDir + "/" + s_name;
    std::vector<Slice> vSlices;
    if (!ReadSlicesFromFile(sPath, vSlices))
      continue;
    const Slice *pSlice = PickSlice(vSlices);
    if (pSlice && pSlice->cputype == OwnCpuType())
      return sPath;
    if (sFallback.empty())
      sFallback = sPath;
  }

  return sFallback;
}


bool platform::InspectBinary(const std::string &s_name, BinaryInfo &info)
{
  info = BinaryInfo();
  posix::SetLastDlError("");

  std::string sPath = posix::FindLibrary(s_name);
  if (sPath.empty())
  {
    errno = ENOENT;
    return false;
  }

  char szResolved[PATH_MAX];
  if (realpath(sPath.c_str(), szResolved))
    sPath = szResolved;

  MappedFile file;
  if (!file.Open(sPath))
    return false;

  std::vector<Slice> vSlices;
  const Slice *pSlice = ReadSlices(file.pData, file.nSize, file.nSize, vSlices) ? PickSlice(vSlices) : nullptr;
  if (!pSlice || !ParseMachO(file.pData + pSlice->offset, pSlice->size, sPath, info))
  {
    info = BinaryInfo();
    errno = ENOEXEC;
    return false;
  }

  info.path = sPath;
  info.is64Bit = (pSlice->cputype & kCpuArch64) != 0;
  info.machine = MachineName(pSlice->cputype);
  return true;
}


// Windows only
bool platform::IsMsvcBuilt(const BinaryInfo &)
{
  return false;
}


bool platform::IsMinGWBuilt(const BinaryInfo &)
{
  return false;
}


bool platform::IsVCRuntimeInstalled(const std::string &s_year, bool b_64bit)
{
  (void)s_year;
  (void)b_64bit;
  return false;
}
