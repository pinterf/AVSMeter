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


#include "platform/process_stats.h"

#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include <unistd.h>
#if defined(__APPLE__)
#include <mach/mach.h>
#include <sys/resource.h>
#endif


#if defined(__APPLE__)
// macOS has no /proc: the Mach host and task statistics. Unit: microseconds for both.
bool platform::GetCpuTimes(CpuTimes &times)
{
  times = CpuTimes();

  // all CPUs: user + system + idle + nice ticks (CLK_TCK)
  host_cpu_load_info_data_t load;
  mach_msg_type_number_t uiCount = HOST_CPU_LOAD_INFO_COUNT;
  if (host_statistics(mach_host_self(), HOST_CPU_LOAD_INFO, (host_info_t)&load, &uiCount) != KERN_SUCCESS)
    return false;

  uint64_t uiTicks = 0;
  for (int i = 0; i < CPU_STATE_MAX; i++)
    uiTicks += load.cpu_ticks[i];
  long lTck = sysconf(_SC_CLK_TCK);
  if (uiTicks == 0 || lTck <= 0)
    return false;

  // this process: getrusage is in real time units (task_info's thread times are not on Apple silicon)
  struct rusage ru;
  if (getrusage(RUSAGE_SELF, &ru) != 0)
    return false;

  times.system = uiTicks * 1000000ull / (uint64_t)lTck;
  times.process = (uint64_t)ru.ru_utime.tv_sec * 1000000ull + (uint64_t)ru.ru_utime.tv_usec +
                  (uint64_t)ru.ru_stime.tv_sec * 1000000ull + (uint64_t)ru.ru_stime.tv_usec;
  return true;
}


uint64_t platform::ProcessWorkingSetBytes()
{
  mach_task_basic_info_data_t info;
  mach_msg_type_number_t uiCount = MACH_TASK_BASIC_INFO_COUNT;
  if (task_info(mach_task_self(), MACH_TASK_BASIC_INFO, (task_info_t)&info, &uiCount) != KERN_SUCCESS)
    return 0;

  return (uint64_t)info.resident_size;
}


unsigned platform::ProcessThreadCount()
{
  thread_act_array_t threads = nullptr;
  mach_msg_type_number_t nThreads = 0;
  if (task_threads(mach_task_self(), &threads, &nThreads) != KERN_SUCCESS)
    return 0;

  for (mach_msg_type_number_t i = 0; i < nThreads; i++)
    mach_port_deallocate(mach_task_self(), threads[i]);
  vm_deallocate(mach_task_self(), (vm_address_t)threads, nThreads * sizeof(thread_act_t));

  return (unsigned)nThreads;
}
#else
namespace
{
  // Fields of /proc/self/stat after the command name, which may contain spaces and ')'.
  // Index 0 is field 3 (state) of proc(5).
  bool ReadSelfStat(std::vector<std::string> &v_fields)
  {
    std::ifstream file("/proc/self/stat");
    std::string sLine;
    if (!std::getline(file, sLine))
      return false;

    size_t nPos = sLine.rfind(')');
    if (nPos == std::string::npos)
      return false;

    std::istringstream fields(sLine.substr(nPos + 1));
    v_fields.clear();
    for (std::string sField; fields >> sField;)
      v_fields.push_back(sField);

    return v_fields.size() > 17;
  }
}


// Both /proc/stat and /proc/self/stat count in clock ticks (USER_HZ).
bool platform::GetCpuTimes(CpuTimes &times)
{
  times = CpuTimes();

  std::ifstream stat("/proc/stat");
  std::string sLabel;
  if (!(stat >> sLabel) || sLabel != "cpu")
    return false;

  // user nice system idle iowait irq softirq steal; guest and guest_nice are already in user and nice
  uint64_t uiSystem = 0;
  for (int i = 0; i < 8; i++)
  {
    uint64_t uiValue = 0;
    if (!(stat >> uiValue))
      break;
    uiSystem += uiValue;
  }

  std::vector<std::string> vFields;
  if (uiSystem == 0 || !ReadSelfStat(vFields))
    return false;

  times.system = uiSystem;
  times.process = std::strtoull(vFields[11].c_str(), nullptr, 10) + std::strtoull(vFields[12].c_str(), nullptr, 10); // utime + stime

  return true;
}


uint64_t platform::ProcessWorkingSetBytes()
{
  std::ifstream statm("/proc/self/statm");
  uint64_t uiSize = 0, uiResident = 0;
  if (!(statm >> uiSize >> uiResident))
    return 0;

  return uiResident * (uint64_t)sysconf(_SC_PAGESIZE);
}


unsigned platform::ProcessThreadCount()
{
  std::vector<std::string> vFields;
  if (!ReadSelfStat(vFields))
    return 0;

  return (unsigned)std::strtoul(vFields[17].c_str(), nullptr, 10); // num_threads
}
#endif
