/*
  This file is part of AVSMeter, (c) Groucho2004.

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


#if !defined(_PLATFORM_GPU_SENSORS_H)
#define _PLATFORM_GPU_SENSORS_H

#include <cstdint>
#include <string>

namespace platform
{
  // GPU information and sensor readings. Windows: GPU-Z shared memory interface when GPU-Z runs,
  // otherwise the GPU performance counters of Windows (PDH, Windows 10 1709+) and DXGI adapter info.
  // POSIX: NVIDIA Management Library (libnvidia-ml.so.1, loaded at run time), or for AMD (amdgpu)
  // and Intel (i915, xe) sysfs, hwmon and the DRM fdinfo of this process.
  class GpuSensors
  {
  public:
    GpuSensors();
    ~GpuSensors();
    GpuSensors(const GpuSensors &) = delete;
    GpuSensors &operator=(const GpuSensors &) = delete;

    struct Sensors
    {
      uint8_t  GPULoad;
      uint8_t  VPULoad;
      uint8_t  GPUTemp;
      double   PowerConsumption;
      uint32_t MemoryUsedGeneral;
      uint32_t MemoryUsedDedicated;
      uint32_t MemoryUsedDynamic;
      bool     ReadError;
    } sensors;

    struct Data
    {
      std::string GPUZVersion;
      std::string CardName;
      std::string GPUName;
      std::string MemSize;
      std::string OpenCLVersion;
      std::string CudaVersion;    // NVML: CUDA version of the driver (no OpenCL query there)
      std::string DriverVersion;
      bool        NVVPU;
      bool        GeneralMem;
      bool        DynamicMem;
      bool        DedicatedMem;
      bool        Power;          // power reading available
      std::string SharedMemName = "Dynamic"; // label of MemoryUsedDynamic (GPU-Z: "Dynamic", counters: "Shared")
      std::string Source;         // where the readings come from, for the log
    } data;

    // Init() sets bInitialized, or sError on failure; it reads data on success.
    // s_select (lower case): "" = default GPU; POSIX: "nvidia", an NVML index ("0", "1", ...), "amd" or "intel".
    // Windows: "gpuz", "nvidia", "amd", "intel", "qualcomm" or an adapter index ("0", "1", ...).
    void Init(const std::string &s_select = "");
    void Release();
    void ReadSensors();
    void ReadData();
    bool bInitialized;
    std::string sError;
    std::string sNote; // set by Init(): e.g. which of several GPUs is measured

  private:
    void *hMapFile;
    void *pMapAddr;
    struct Nvml;
    Nvml *pNvml = nullptr;
    struct Drm;
    Drm *pDrm = nullptr;
    bool InitNvml(unsigned int ui_index, const std::string &s_select);
    bool InitDrm(unsigned int ui_vendor);
    struct Pdh;
    Pdh *pPdh = nullptr;
    bool InitGpuz();
    bool InitPdh(const std::string &s_select);
    void ReadSensorsPdh();
  };
}


#endif //_PLATFORM_GPU_SENSORS_H
