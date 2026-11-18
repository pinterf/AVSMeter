/*
  This file is part of AVSMeter, (c) Groucho2004, 2026 pinterf.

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


#include "platform/gpu_sensors.h"
#include "Utility.h"
#include "platform/win32/utf_win32.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cwchar>
#include <cwctype>
#include <map>
#include <vector>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <dxgi.h>
#include <pdh.h>
#include <pdhmsg.h>


namespace
{
  // GPU-Z shared memory layout, version 1
  const char *SHMEM_NAME = "GPUZShMem";
  const int MAX_RECORDS = 128;

  #pragma pack(push, 1)

  typedef struct GPUZ_RECORD
  {
    WCHAR key[256];
    WCHAR value[256];
  } GPUZ_RECORD;

  typedef struct GPUZ_SENSOR_RECORD
  {
    WCHAR name[256];
    WCHAR unit[8];
    UINT32 digits;
    double value;
  } GPUZ_SENSOR_RECORD;

  typedef struct GPUZ_SH_MEM
  {
    UINT32 version;      // Version number, 1 for the struct here
    volatile LONG busy;  // Is data being accessed?
    UINT32 lastUpdate;   // GetTickCount() of last update
    GPUZ_RECORD data[MAX_RECORDS];
    GPUZ_SENSOR_RECORD sensors[MAX_RECORDS];
  } GPUZ_SH_MEM, *LPGPUZ_SH_MEM;

  #pragma pack(pop)


  // ---- Windows GPU performance counters ----
  // The counter instances are named like Task Manager uses them:
  //   GPU Engine:         pid_1304_luid_0x00000000_0x0000EE5C_phys_0_eng_3_engtype_VideoDecode
  //   GPU Adapter Memory: luid_0x00000000_0x0000EE5C_phys_0
  // Engine types differ by vendor (3D, Compute, Copy, VideoDecode, VideoEncode, VideoProcessing,
  // and unnamed ones); the case of the names varies, so they are compared in lower case.
  // Collecting the counters takes up to ~15 ms, so they are read at most every PDH_MIN_INTERVAL_MS.
  const DWORD PDH_MIN_INTERVAL_MS = 500;

  std::wstring Lower(std::wstring s)
  {
    for (auto &c : s)
      c = (wchar_t)towlower(c);
    return s;
  }

  std::wstring LuidKey(LUID l)
  {
    wchar_t wsz[64];
    swprintf(wsz, 64, L"luid_0x%08x_0x%08x", (unsigned int)l.HighPart, (unsigned int)l.LowPart);
    return wsz;
  }

  struct Adapter
  {
    std::wstring name;
    std::wstring luid;    // LuidKey()
    UINT vendor = 0;
    SIZE_T dedicated = 0; // bytes
    SIZE_T shared = 0;
    std::string driver;   // user mode driver version
  };

  // Hardware adapters (no WARP / Basic Render Driver), in DXGI order: the first is the primary display adapter
  std::vector<Adapter> HardwareAdapters()
  {
    std::vector<Adapter> v;
    IDXGIFactory1 *pFactory = NULL;
    if (FAILED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), (void **)&pFactory)))
      return v;
    IDXGIAdapter1 *pAdapter = NULL;
    for (UINT i = 0; pFactory->EnumAdapters1(i, &pAdapter) != DXGI_ERROR_NOT_FOUND; i++)
    {
      DXGI_ADAPTER_DESC1 desc;
      if (SUCCEEDED(pAdapter->GetDesc1(&desc)))
      {
        const UINT DXGI_FLAG_SOFTWARE = 2; // DXGI_ADAPTER_FLAG_SOFTWARE (DXGI 1.2)
        bool bSoftware = ((desc.Flags & DXGI_FLAG_SOFTWARE) != 0) || ((desc.VendorId == 0x1414) && (desc.DeviceId == 0x8c));
        if (!bSoftware)
        {
          Adapter a;
          a.name = desc.Description;
          a.luid = LuidKey(desc.AdapterLuid);
          a.vendor = desc.VendorId;
          a.dedicated = desc.DedicatedVideoMemory;
          a.shared = desc.SharedSystemMemory;
          LARGE_INTEGER umd;
          if (SUCCEEDED(pAdapter->CheckInterfaceSupport(__uuidof(IDXGIDevice), &umd)))
          {
            char sz[64];
            snprintf(sz, sizeof(sz), "%u.%u.%u.%u", (unsigned int)HIWORD(umd.HighPart), (unsigned int)LOWORD(umd.HighPart),
                     (unsigned int)HIWORD(umd.LowPart), (unsigned int)LOWORD(umd.LowPart));
            a.driver = sz;
          }
          v.push_back(a);
        }
      }
      pAdapter->Release();
    }
    pFactory->Release();
    return v;
  }

  bool VendorMatches(const Adapter &a, const std::string &s_vendor)
  {
    std::wstring name = Lower(a.name);
    if (s_vendor == "nvidia")
      return (a.vendor == 0x10DE) || (name.find(L"nvidia") != std::wstring::npos);
    if (s_vendor == "amd")
      return (a.vendor == 0x1002) || (a.vendor == 0x1022) || (name.find(L"amd") != std::wstring::npos) || (name.find(L"radeon") != std::wstring::npos);
    if (s_vendor == "intel")
      return (a.vendor == 0x8086) || (name.find(L"intel") != std::wstring::npos);
    if (s_vendor == "qualcomm")
      return (a.vendor == 0x5143) || (a.vendor == 0x17CB) || (a.vendor == 0x4D4F4351) ||
             (name.find(L"qualcomm") != std::wstring::npos) || (name.find(L"adreno") != std::wstring::npos);
    return false;
  }

  // Instance name and value of every instance of a (wildcard) counter. Invalid values are skipped.
  bool CounterArray(PDH_HCOUNTER h_counter, DWORD dw_format, std::vector<std::pair<std::wstring, PDH_FMT_COUNTERVALUE>> &out)
  {
    out.clear();
    DWORD dwSize = 0, dwCount = 0;
    PDH_STATUS st = PdhGetFormattedCounterArrayW(h_counter, dw_format, &dwSize, &dwCount, NULL);
    if (st != (PDH_STATUS)PDH_MORE_DATA)
      return st == ERROR_SUCCESS;
    std::vector<BYTE> buf(dwSize);
    PDH_FMT_COUNTERVALUE_ITEM_W *pItems = (PDH_FMT_COUNTERVALUE_ITEM_W *)buf.data();
    if (PdhGetFormattedCounterArrayW(h_counter, dw_format, &dwSize, &dwCount, pItems) != ERROR_SUCCESS)
      return false;
    for (DWORD i = 0; i < dwCount; i++)
      if ((pItems[i].FmtValue.CStatus == PDH_CSTATUS_VALID_DATA) || (pItems[i].FmtValue.CStatus == PDH_CSTATUS_NEW_DATA))
        out.push_back({ Lower(pItems[i].szName), pItems[i].FmtValue });
    return true;
  }

  // Instance names of a counter after one collection (the raw values exist then, the formatted ones of a rate counter not yet)
  std::vector<std::wstring> CounterInstances(PDH_HCOUNTER h_counter)
  {
    std::vector<std::wstring> v;
    DWORD dwSize = 0, dwCount = 0;
    if (PdhGetRawCounterArrayW(h_counter, &dwSize, &dwCount, NULL) != (PDH_STATUS)PDH_MORE_DATA)
      return v;
    std::vector<BYTE> buf(dwSize);
    PDH_RAW_COUNTER_ITEM_W *pItems = (PDH_RAW_COUNTER_ITEM_W *)buf.data();
    if (PdhGetRawCounterArrayW(h_counter, &dwSize, &dwCount, pItems) != ERROR_SUCCESS)
      return v;
    for (DWORD i = 0; i < dwCount; i++)
      v.push_back(Lower(pItems[i].szName));
    return v;
  }

  std::string PdhErrorText(PDH_STATUS st)
  {
    char sz[32];
    snprintf(sz, sizeof(sz), "0x%08lX", (unsigned long)st);
    if ((st == (PDH_STATUS)PDH_CSTATUS_NO_OBJECT) || (st == (PDH_STATUS)PDH_CSTATUS_NO_COUNTER))
      return std::string("not available (Windows 10 version 1709 or later is needed), PDH error ") + sz;
    return std::string("PDH error ") + sz;
  }
}


struct platform::GpuSensors::Pdh
{
  PDH_HQUERY query = NULL;
  PDH_HCOUNTER engine = NULL;
  PDH_HCOUNTER dedicated = NULL;
  PDH_HCOUNTER shared = NULL;
  std::wstring luid;     // instance prefix of the measured adapter
  DWORD dwLastCollect = 0;
  bool bCollected = false;
};


platform::GpuSensors::GpuSensors()
{
  sensors.GPULoad = 0;
  sensors.VPULoad = 0;
  sensors.GPUTemp = 0;
  sensors.PowerConsumption = 0.0;
  sensors.MemoryUsedGeneral = 0;
  sensors.MemoryUsedDedicated = 0;
  sensors.MemoryUsedDynamic = 0;
  sensors.ReadError = false;
  data.NVVPU = false;
  data.GeneralMem = false;
  data.DynamicMem = false;
  data.DedicatedMem = false;
  data.Power = false;
  sError = "";
  bInitialized = false;
  pMapAddr = NULL;
  hMapFile = NULL;
}

platform::GpuSensors::~GpuSensors()
{
  Release();
}


// Without a selection GPU-Z is used when it runs (it also gives the power draw), otherwise the
// Windows GPU counters of the primary GPU. A vendor or index selects an adapter for the counters,
// "gpuz" requires GPU-Z.
void platform::GpuSensors::Init(const std::string &s_select)
{
  Release();
  sError = "";
  sNote = "";

  if (s_select == "gpuz")
  {
    InitGpuz();
    return;
  }

  if (s_select.empty())
  {
    if (InitGpuz())
      return;
    std::string sGpuzError = sError;
    sError = "";
    if (InitPdh(s_select))
      return;
#if defined(_M_ARM64) || defined(__aarch64__)
    (void)sGpuzError;
#else
    sError += "\n\nOr start GPU-Z (" + sGpuzError.substr(sGpuzError.find('\n') + 1) + ")";
#endif
    return;
  }

  InitPdh(s_select);
}


bool platform::GpuSensors::InitGpuz()
{
  if ((hMapFile = OpenFileMappingA(FILE_MAP_ALL_ACCESS, false, SHMEM_NAME)) == 0)
  {
    DWORD dwLastError = GetLastError();
    sError = CUtils().SysErrorMessage();
    if (sError == "")
      sError = "Error initializing GPU-Z memory interface";
    else
    {
      if (dwLastError == ERROR_FILE_NOT_FOUND)
        sError += "\nMake sure that GPU-Z is running.\n\nGPU-Z can be downloaded here:\nhttps://www.techpowerup.com/download/gpu-z/";
    }

    sError = "Cannot initialize GPU-Z shared memory interface:\n" + sError;
    return false;
  }

  if ((pMapAddr = MapViewOfFile((HANDLE)hMapFile, FILE_MAP_ALL_ACCESS, 0, 0, 0)) == 0)
  {
    sError = CUtils().SysErrorMessage();
    if (sError == "")
      sError = "Error initializing GPU-Z memory interface";
    sError = "Cannot initialize GPU-Z shared memory interface:\n" + sError;
    if (hMapFile)
      CloseHandle((HANDLE)hMapFile);
    hMapFile = NULL;
    return false;
  }

  bInitialized = true;
  ReadData();

  return true;
}


bool platform::GpuSensors::InitPdh(const std::string &s_select)
{
  const char *pszPrefix = "Windows GPU performance counters: ";
  bool bIndex = !s_select.empty() && (s_select.find_first_not_of("0123456789") == std::string::npos) && (s_select.length() <= 2);
  if (!s_select.empty() && !bIndex && (s_select != "nvidia") && (s_select != "amd") && (s_select != "intel") && (s_select != "qualcomm"))
  {
    sError = "\"-gpu=" + s_select + "\": unknown GPU, use \"nvidia\", \"amd\", \"intel\", \"qualcomm\", \"gpuz\" or a GPU index (0, 1, ...)";
    return false;
  }

  Pdh *p = new Pdh;
  PDH_STATUS st = PdhOpenQueryW(NULL, 0, &p->query);
  if (st == ERROR_SUCCESS)
    st = PdhAddEnglishCounterW(p->query, L"\\GPU Engine(*)\\Utilization Percentage", 0, &p->engine);
  if (st == ERROR_SUCCESS)
  {
    // memory counters are optional
    if (PdhAddEnglishCounterW(p->query, L"\\GPU Adapter Memory(*)\\Dedicated Usage", 0, &p->dedicated) != ERROR_SUCCESS)
      p->dedicated = NULL;
    if (PdhAddEnglishCounterW(p->query, L"\\GPU Adapter Memory(*)\\Shared Usage", 0, &p->shared) != ERROR_SUCCESS)
      p->shared = NULL;
    st = PdhCollectQueryData(p->query);
  }
  if (st != ERROR_SUCCESS)
  {
    sError = pszPrefix + PdhErrorText(st);
    if (p->query)
      PdhCloseQuery(p->query);
    delete p;
    return false;
  }
  p->dwLastCollect = GetTickCount();

  // GPUs: hardware adapters that have engine counters
  std::vector<std::wstring> instances = CounterInstances(p->engine);
  std::vector<Adapter> gpus;
  for (const Adapter &a : HardwareAdapters())
    if (std::any_of(instances.begin(), instances.end(), [&](const std::wstring &s) { return s.find(L"_" + a.luid + L"_") != std::wstring::npos; }))
      gpus.push_back(a);

  std::string sList;
  for (size_t i = 0; i < gpus.size(); i++)
    sList += "\n  " + std::to_string(i) + ": " + platform::win32::WideToUtf8(gpus[i].name.c_str());

  size_t uiSel = 0;
  if (gpus.empty())
    sError = std::string(pszPrefix) + "no GPU found (only software adapters)";
  else if (bIndex)
  {
    uiSel = (size_t)std::stoul(s_select);
    if (uiSel >= gpus.size())
      sError = "No GPU with index " + s_select + ", available:" + sList;
  }
  else if (!s_select.empty())
  {
    auto it = std::find_if(gpus.begin(), gpus.end(), [&](const Adapter &a) { return VendorMatches(a, s_select); });
    if (it == gpus.end())
    {
      const char *pszVendor = (s_select == "nvidia") ? "NVIDIA" : (s_select == "amd") ? "AMD" : (s_select == "intel") ? "Intel" : "Qualcomm";
      sError = std::string("No ") + pszVendor + " GPU found, available:" + sList;
    }
    else
      uiSel = (size_t)(it - gpus.begin());
  }
  if (!sError.empty())
  {
    PdhCloseQuery(p->query);
    delete p;
    return false;
  }

  // The list helps when the choice was not explicit: no selection, or a vendor with several GPUs
  size_t uiCandidates = s_select.empty() ? gpus.size() :
    (size_t)std::count_if(gpus.begin(), gpus.end(), [&](const Adapter &a) { return !bIndex && VendorMatches(a, s_select); });
  if (uiCandidates > 1)
    sNote = "Several GPUs, measuring GPU " + std::to_string(uiSel) + " (select one with -gpu=n):" + sList;

  const Adapter &gpu = gpus[uiSel];
  p->luid = gpu.luid;
  pPdh = p;

  data = Data();
  data.CardName = platform::win32::WideToUtf8(gpu.name.c_str());
  if (gpus.size() > 1)
    data.CardName += " (GPU " + std::to_string(uiSel) + ")";
  data.MemSize = "dedicated " + std::to_string((unsigned long long)(gpu.dedicated >> 20)) + " MiB, shared " +
                 std::to_string((unsigned long long)(gpu.shared >> 20)) + " MiB";
  data.DriverVersion = gpu.driver.empty() ? "n/a" : gpu.driver;
  // VPU: the video engines (Intel encodes on its VideoDecode engine, too)
  data.NVVPU = std::any_of(instances.begin(), instances.end(), [&](const std::wstring &s)
    { return (s.find(L"_" + gpu.luid + L"_") != std::wstring::npos) && (s.find(L"_engtype_video") != std::wstring::npos); });
  data.DedicatedMem = (p->dedicated != NULL) && (gpu.dedicated >= ((SIZE_T)256 << 20)); // not for an iGPU's small carve-out
  data.DynamicMem = (p->shared != NULL);
  data.SharedMemName = "Shared";
  data.Power = false;
  data.Source = "Windows GPU performance counters (engine busy time, all processes)";

  bInitialized = true;
  return true;
}


void platform::GpuSensors::Release()
{
  if (pPdh)
  {
    if (pPdh->query)
      PdhCloseQuery(pPdh->query);
    delete pPdh;
    pPdh = NULL;
  }

  if (pMapAddr)
    UnmapViewOfFile(pMapAddr);
  if (hMapFile)
    CloseHandle((HANDLE)hMapFile);

  pMapAddr = NULL;
  hMapFile = NULL;
  bInitialized = false;

  return;
}


void platform::GpuSensors::ReadData()
{
  if (pPdh)
    return; // set by InitPdh()

  LPGPUZ_SH_MEM lpMem = (LPGPUZ_SH_MEM)pMapAddr;

  uint8_t nCUDA = 0;
  double dCUDACaps = 0.0;
  data.NVVPU = false;
  data.GeneralMem = false;
  data.DedicatedMem = false;
  data.DynamicMem = false;
  data.Power = true;
  data.Source = "GPU-Z shared memory";

  for (int i = 0; i < MAX_RECORDS; i++)
  {
    std::wstring wsKey(lpMem->data[i].key, wcsnlen(lpMem->data[i].key, 256));
    std::wstring wsValue(lpMem->data[i].value, wcsnlen(lpMem->data[i].value, 256));
    std::string sKey = platform::win32::WideToUtf8(wsKey.c_str());
    std::string sValue = platform::win32::WideToUtf8(wsValue.c_str());
    sKey.erase(sKey.find_last_not_of(" \t\n\r") + 1);
    sKey.erase(0, sKey.find_first_not_of(" \t\n\r"));
    sValue.erase(sValue.find_last_not_of(" \t\n\r") + 1);
    sValue.erase(0, sValue.find_first_not_of(" \t\n\r"));
    std::transform(sKey.begin(), sKey.end(), sKey.begin(), [](unsigned char c) { return (char)toupper(c); });

    if ((sValue == "") || (sValue == "0"))
      sValue = "n/a";

    if (sKey == "CARDNAME")        data.CardName = sValue;
    if (sKey == "GPUNAME")         data.GPUName = sValue;
    if (sKey == "MEMSIZE")         data.MemSize = sValue;
    if (sKey == "DRIVERVERSION")   data.DriverVersion = sValue;
    if (sKey == "OPENCL_VERSION")  data.OpenCLVersion = sValue;
    if (sKey == "CUDA")            nCUDA = (uint8_t)atol(sValue.c_str());
    if (sKey == "CUDA_CAPABILITY") dCUDACaps = atof(sValue.c_str());
  }

  if ((nCUDA != 0) && (dCUDACaps >= 1.0))
    data.NVVPU = true;

  return;
}


void platform::GpuSensors::ReadSensorsPdh()
{
  DWORD dwNow = GetTickCount();
  if (pPdh->bCollected && ((dwNow - pPdh->dwLastCollect) < PDH_MIN_INTERVAL_MS))
    return; // keep the last values
  if (PdhCollectQueryData(pPdh->query) != ERROR_SUCCESS)
  {
    sensors.ReadError = true;
    return;
  }
  pPdh->dwLastCollect = dwNow;
  pPdh->bCollected = true;

  // Per engine of the adapter: the sum over the processes; per engine type the busiest engine.
  // GPU load: the busiest non-video engine type, VPU load: the busiest video engine type.
  const std::wstring sLuid = L"_" + pPdh->luid + L"_";
  std::vector<std::pair<std::wstring, PDH_FMT_COUNTERVALUE>> values;
  std::map<std::wstring, double> engines; // "phys_0_eng_3_engtype_videodecode" -> sum
  if (CounterArray(pPdh->engine, PDH_FMT_DOUBLE | PDH_FMT_NOCAP100, values))
    for (const auto &v : values)
    {
      size_t pos = v.first.find(sLuid);
      if (pos != std::wstring::npos)
        engines[v.first.substr(pos + sLuid.length())] += v.second.doubleValue;
    }
  double dGPU = 0.0, dVPU = 0.0;
  for (const auto &e : engines)
  {
    size_t pos = e.first.find(L"_engtype_");
    bool bVideo = (pos != std::wstring::npos) && (e.first.compare(pos + 9, 5, L"video") == 0);
    double &d = bVideo ? dVPU : dGPU;
    d = (std::max)(d, e.second);
  }
  sensors.GPULoad = (uint8_t)((std::min)(dGPU, 100.0) + 0.5);
  sensors.VPULoad = (uint8_t)((std::min)(dVPU, 100.0) + 0.5);

  // Adapter memory, bytes
  const std::wstring sAdapter = pPdh->luid + L"_";
  for (int i = 0; i < 2; i++)
  {
    PDH_HCOUNTER h = (i == 0) ? pPdh->dedicated : pPdh->shared;
    if (!h || !CounterArray(h, PDH_FMT_LARGE, values))
      continue;
    LONGLONG llBytes = 0;
    for (const auto &v : values)
      if (v.first.compare(0, sAdapter.length(), sAdapter) == 0)
        llBytes += v.second.largeValue;
    uint32_t uiMiB = (uint32_t)((llBytes + 512 * 1024) / (1024 * 1024));
    if (i == 0)
      sensors.MemoryUsedDedicated = uiMiB;
    else
      sensors.MemoryUsedDynamic = uiMiB;
  }
}


void platform::GpuSensors::ReadSensors()
{
  if (pPdh)
  {
    ReadSensorsPdh();
    return;
  }

  sensors.GPULoad = 0;
  sensors.VPULoad = 0;
  sensors.PowerConsumption = 0.0;
  sensors.MemoryUsedGeneral = 0;
  sensors.MemoryUsedDedicated = 0;
  sensors.MemoryUsedDynamic = 0;


  LPGPUZ_SH_MEM lpMem = (LPGPUZ_SH_MEM)pMapAddr;
  if (lpMem->version == 0)
    sensors.ReadError = true;


  for (int i = 0; i < MAX_RECORDS; i++)
  {
    if (wcslen(lpMem->sensors[i].name) < 2)
      continue;

    if (_wcsicmp(lpMem->sensors[i].name, L"Board Power Draw") == 0)
    {
      sensors.PowerConsumption = (double)(lpMem->sensors[i].value + 0.5);
      continue;
    }
    if (_wcsicmp(lpMem->sensors[i].name, L"Power Consumption (W)") == 0)
    {
      sensors.PowerConsumption = (double)(lpMem->sensors[i].value + 0.5);
      continue;
    }
    if (_wcsicmp(lpMem->sensors[i].name, L"GPU Load") == 0)
    {
      sensors.GPULoad = (uint8_t)(lpMem->sensors[i].value + 0.5);
      continue;
    }
    if ((data.NVVPU) && (_wcsicmp(lpMem->sensors[i].name, L"Video Engine Load") == 0))
    {
      sensors.VPULoad = (uint8_t)(lpMem->sensors[i].value + 0.5);
      continue;
    }
    if (_wcsicmp(lpMem->sensors[i].name, L"Memory Used") == 0)
    {
      data.GeneralMem = true;
      sensors.MemoryUsedGeneral = (uint32_t)(lpMem->sensors[i].value + 0.5);
      continue;
    }
    if (_wcsicmp(lpMem->sensors[i].name, L"Memory Usage (Dedicated)") == 0)
    {
      data.DedicatedMem = true;
      sensors.MemoryUsedDedicated = (uint32_t)(lpMem->sensors[i].value + 0.5);
      continue;
    }
    if (_wcsicmp(lpMem->sensors[i].name, L"Memory Usage (Dynamic)") == 0)
    {
      data.DynamicMem = true;
      sensors.MemoryUsedDynamic = (uint32_t)(lpMem->sensors[i].value + 0.5);
    }
  }

  return;
}
