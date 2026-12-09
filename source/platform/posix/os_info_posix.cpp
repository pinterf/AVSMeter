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


#include "platform/os_info.h"

#include <cstring>
#include <fstream>
#include <map>
#include <set>

#include <sys/utsname.h>
#if defined(__APPLE__)
#include <sys/sysctl.h>
#endif


namespace
{
#if defined(__APPLE__)
  std::string SysctlString(const char *psz_name)
  {
    size_t uiLen = 0;
    if (sysctlbyname(psz_name, nullptr, &uiLen, nullptr, 0) != 0 || uiLen == 0)
      return "";
    std::string s(uiLen, '\0');
    if (sysctlbyname(psz_name, &s[0], &uiLen, nullptr, 0) != 0)
      return "";
    s.resize(strnlen(s.c_str(), uiLen));
    return s;
  }


  // 32 or 64 bit integer values
  int SysctlInt(const char *psz_name, int i_default = 0)
  {
    int64_t iValue = 0;
    size_t uiLen = sizeof(iValue);
    if (sysctlbyname(psz_name, &iValue, &uiLen, nullptr, 0) != 0)
      return i_default;
    if (uiLen == sizeof(int32_t))
    {
      int32_t i32;
      memcpy(&i32, &iValue, sizeof(i32));
      return i32;
    }
    return (uiLen == sizeof(int64_t)) ? (int)iValue : i_default;
  }


  // "macOS 15.2 (24C101)": product version and build; under Rosetta 2 a note, the CPU is not the one in uname
  std::string DistributionName()
  {
    std::string sVersion = SysctlString("kern.osproductversion");
    std::string sBuild = SysctlString("kern.osversion");
    std::string sName = "macOS";
    if (!sVersion.empty())
      sName += " " + sVersion;
    if (!sBuild.empty())
      sName += " (" + sBuild + ")";
    if (SysctlInt("sysctl.proc_translated") == 1)
      sName += ", Rosetta 2";
    return sName;
  }
#else
  // os-release(5): KEY=value lines, value optionally quoted with shell-style escapes
  std::string DistributionName()
  {
    std::ifstream file("/etc/os-release");
    if (!file)
      file.open("/usr/lib/os-release");
    if (!file)
      return "";

    std::map<std::string, std::string> values;
    std::string sLine;
    while (std::getline(file, sLine))
    {
      size_t pos = sLine.find('=');
      if (pos == std::string::npos || sLine[0] == '#')
        continue;

      std::string sValue = sLine.substr(pos + 1);
      if (!sValue.empty() && sValue.back() == '\r')
        sValue.pop_back();
      if (sValue.size() >= 2 && (sValue[0] == '"' || sValue[0] == '\'') && sValue.back() == sValue[0])
      {
        std::string sUnquoted;
        for (size_t i = 1; i + 1 < sValue.size(); i++)
        {
          if (sValue[i] == '\\' && i + 2 < sValue.size())
            i++;
          sUnquoted += sValue[i];
        }
        sValue = sUnquoted;
      }
      values[sLine.substr(0, pos)] = sValue;
    }

    if (!values["PRETTY_NAME"].empty())
      return values["PRETTY_NAME"];

    std::string sName = values["NAME"].empty() ? "Linux" : values["NAME"];
    return values["VERSION"].empty() ? sName : sName + " " + values["VERSION"];
  }
#endif
}


// e.g. "Ubuntu 26.04.1 LTS, Linux 6.18.58.1-microsoft-standard-WSL2 (x86_64)"
std::string platform::OsVersion()
{
  std::string sDistribution = DistributionName();

  struct utsname un;
  if (uname(&un) != 0)
    return sDistribution.empty() ? "Unknown OS" : sDistribution;

  std::string sKernel = std::string(un.sysname) + " " + un.release + " (" + un.machine + ")";
  return sDistribution.empty() ? sKernel : sDistribution + ", " + sKernel;
}


bool platform::Is64BitOS()
{
  if (sizeof(void *) == 8)
    return true;

  struct utsname un;
  if (uname(&un) != 0)
    return false;

  return (std::strstr(un.machine, "64") != nullptr);
}


#if defined(__APPLE__)
// Apple silicon: libcpuid cannot read the ID registers from user mode on macOS; the kernel tells
// the brand, the core counts per performance level and the features (hw.optional.arm.FEAT_*, the
// same source as AviSynth+'s CPU detection). Intel Macs are identified by libcpuid (cpuid).
bool platform::GetOsCpuInfo(OsCpuInfo &info)
{
  info = OsCpuInfo();
  info.brand = SysctlString("machdep.cpu.brand_string");
  info.cores = SysctlInt("hw.physicalcpu");
  info.logical_cores = SysctlInt("hw.logicalcpu");
  if (info.brand.empty() && info.cores == 0)
    return false;

  // "Apple M2 (4P + 4E)": performance levels, perflevel0 is the fastest
  int nLevels = SysctlInt("hw.nperflevels");
  if (nLevels > 1)
  {
    std::string sLevels;
    for (int i = 0; i < nLevels; i++)
    {
      std::string sPrefix = "hw.perflevel" + std::to_string(i) + ".";
      int nCores = SysctlInt((sPrefix + "physicalcpu").c_str());
      std::string sName = SysctlString((sPrefix + "name").c_str()); // "Performance", "Efficiency"
      if (nCores == 0)
        continue;
      if (!sLevels.empty())
        sLevels += " + ";
      sLevels += std::to_string(nCores) + (sName.empty() ? "x level " + std::to_string(i) : std::string(1, sName[0]));
    }
    if (!sLevels.empty())
      info.brand += " (" + sLevels + ")";
  }

  // the names of the libcpuid ARM list in SysInfo.cpp
  static const struct { const char *pszSysctl; const char *pszName; } features[] =
  {
    { "hw.optional.AdvSIMD",           "NEON" },
    { "hw.optional.arm.FEAT_FP16",     "FP16" },
    { "hw.optional.arm.FEAT_DotProd",  "DOTPROD" },
    { "hw.optional.arm.FEAT_I8MM",     "I8MM" },
    { "hw.optional.arm.FEAT_BF16",     "BF16" },
    { "hw.optional.arm.FEAT_SVE",      "SVE" },
    { "hw.optional.arm.FEAT_SVE2",     "SVE2" },
    { "hw.optional.arm.FEAT_SME",      "SME" },
    { "hw.optional.arm.FEAT_SME2",     "SME2" },
  };
  for (const auto &f : features)
  {
    bool bHas = (SysctlInt(f.pszSysctl) == 1);
#if defined(__aarch64__)
    // AdvSIMD is part of the arm64 ABI of macOS: also where a VM leaves the sysctl out
    if (std::strcmp(f.pszName, "NEON") == 0)
      bHas = true;
#endif
    if (bHas)
      info.instruction_sets += (info.instruction_sets.empty() ? "" : ", ") + std::string(f.pszName);
  }

  return true;
}
#else
bool platform::GetOsCpuInfo(OsCpuInfo &)
{
  return false;
}
#endif


#if defined(__linux__)
// A core is a distinct /sys/devices/system/cpu/cpuN/topology/thread_siblings_list (core_cpus_list
// from kernel 5.3 on, the old name is kept): the kernel's list of the CPUs sharing that core, so the
// SMT threads of a core give the same string. Unlike a (package, cluster, core_id) key it does not
// rest on how core_id is numbered, which may restart per die or cluster. lscpu counts it this way.
// The list names all CPUs of the core, also those outside v_cpus: one entry per core of v_cpus.
int platform::OsCoreCount(const std::vector<int> &v_cpus)
{
  std::set<std::string> cores;
  for (int iCpu : v_cpus)
  {
    std::ifstream file("/sys/devices/system/cpu/cpu" + std::to_string(iCpu) + "/topology/thread_siblings_list");
    std::string sSiblings;
    if (!std::getline(file, sSiblings) || sSiblings.empty())
      return 0;
    cores.insert(sSiblings);
  }
  return (int)cores.size();
}
#else
int platform::OsCoreCount(const std::vector<int> &)
{
  return 0;
}
#endif
