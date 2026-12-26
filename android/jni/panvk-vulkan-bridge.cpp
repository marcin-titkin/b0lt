// Standalone rootless PanVK-kbase (Mesa 27.0.0) Vulkan 1.4 ICD bridge for b0lt APK.
// Freestanding C++20: zero NDK headers, uses exact Vulkan 1.0/1.4 C ABI structs.
#include "panvk-vulkan-bridge.hpp"

extern "C" {
void* dlopen(const char* filename, int flags);
void* dlsym(void* handle, const char* symbol);
int dlclose(void* handle);

__attribute__((visibility("hidden"))) void* memset(void* dst, int c, unsigned long n) {
  auto* p = static_cast<uint8_t*>(dst);
  for (unsigned long i = 0; i < n; ++i) p[i] = static_cast<uint8_t>(c);
  return dst;
}
}

namespace b0lt::panvk {

namespace {

constexpr int kRtldNow = 0x0002;
constexpr int kRtldLocal = 0x0000;

using VkResult = int32_t;
using VkFlags = uint32_t;
using VkDeviceSize = uint64_t;
using VkBool32 = uint32_t;
using VkInstance = void*;
using VkPhysicalDevice = void*;
using VkDevice = void*;
using VkQueue = void*;
using VkCommandPool = uint64_t;
using VkCommandBuffer = void*;
using VkBuffer = uint64_t;
using VkDeviceMemory = uint64_t;
using VkFence = uint64_t;
using PFN_vkVoidFunction = void (*)();

constexpr VkResult VK_SUCCESS = 0;
constexpr uint32_t VK_STRUCTURE_TYPE_APPLICATION_INFO = 0;
constexpr uint32_t VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO = 1;
constexpr uint32_t VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO = 2;
constexpr uint32_t VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO = 3;
constexpr uint32_t VK_STRUCTURE_TYPE_SUBMIT_INFO = 4;
constexpr uint32_t VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO = 5;
constexpr uint32_t VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO = 12;
constexpr uint32_t VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO = 39;
constexpr uint32_t VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO = 40;
constexpr uint32_t VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO = 42;

constexpr VkFlags VK_BUFFER_USAGE_TRANSFER_DST_BIT = 0x00000002u;
constexpr VkFlags VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT = 0x00000002u;
constexpr VkFlags VK_MEMORY_PROPERTY_HOST_COHERENT_BIT = 0x00000004u;
constexpr VkFlags VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT = 0x00000001u;

struct VkApplicationInfo {
  uint32_t sType;
  const void* pNext;
  const char* pApplicationName;
  uint32_t applicationVersion;
  const char* pEngineName;
  uint32_t engineVersion;
  uint32_t apiVersion;
};

struct VkInstanceCreateInfo {
  uint32_t sType;
  const void* pNext;
  VkFlags flags;
  const VkApplicationInfo* pApplicationInfo;
  uint32_t enabledLayerCount;
  const char* const* ppEnabledLayerNames;
  uint32_t enabledExtensionCount;
  const char* const* ppEnabledExtensionNames;
};

struct VkPhysicalDeviceProperties {
  uint32_t apiVersion;
  uint32_t driverVersion;
  uint32_t vendorID;
  uint32_t deviceID;
  uint32_t deviceType;
  char deviceName[256];
  uint8_t pipelineCacheUUID[16];
  uint8_t limits_and_sparse[1024]; // oversized padding for full Vulkan 1.0 struct (824 bytes total)
};

struct VkMemoryType {
  VkFlags propertyFlags;
  uint32_t heapIndex;
};

struct VkMemoryHeap {
  VkDeviceSize size;
  VkFlags flags;
};

struct VkPhysicalDeviceMemoryProperties {
  uint32_t memoryTypeCount;
  VkMemoryType memoryTypes[32];
  uint32_t memoryHeapCount;
  VkMemoryHeap memoryHeaps[16];
};

struct VkDeviceQueueCreateInfo {
  uint32_t sType;
  const void* pNext;
  VkFlags flags;
  uint32_t queueFamilyIndex;
  uint32_t queueCount;
  const float* pQueuePriorities;
};

struct VkDeviceCreateInfo {
  uint32_t sType;
  const void* pNext;
  VkFlags flags;
  uint32_t queueCreateInfoCount;
  const VkDeviceQueueCreateInfo* pQueueCreateInfos;
  uint32_t enabledLayerCount;
  const char* const* ppEnabledLayerNames;
  uint32_t enabledExtensionCount;
  const char* const* ppEnabledExtensionNames;
  const void* pEnabledFeatures;
};

struct VkBufferCreateInfo {
  uint32_t sType;
  const void* pNext;
  VkFlags flags;
  VkDeviceSize size;
  VkFlags usage;
  uint32_t sharingMode;
  uint32_t queueFamilyIndexCount;
  const uint32_t* pQueueFamilyIndices;
};

struct VkMemoryRequirements {
  VkDeviceSize size;
  VkDeviceSize alignment;
  uint32_t memoryTypeBits;
};

struct VkMemoryAllocateInfo {
  uint32_t sType;
  const void* pNext;
  VkDeviceSize allocationSize;
  uint32_t memoryTypeIndex;
};

struct VkCommandPoolCreateInfo {
  uint32_t sType;
  const void* pNext;
  VkFlags flags;
  uint32_t queueFamilyIndex;
};

struct VkCommandBufferAllocateInfo {
  uint32_t sType;
  const void* pNext;
  VkCommandPool commandPool;
  uint32_t level;
  uint32_t commandBufferCount;
};

struct VkCommandBufferBeginInfo {
  uint32_t sType;
  const void* pNext;
  VkFlags flags;
  const void* pInheritanceInfo;
};

struct VkSubmitInfo {
  uint32_t sType;
  const void* pNext;
  uint32_t waitSemaphoreCount;
  const uint64_t* pWaitSemaphores;
  const VkFlags* pWaitDstStageMask;
  uint32_t commandBufferCount;
  const VkCommandBuffer* pCommandBuffers;
  uint32_t signalSemaphoreCount;
  const uint64_t* pSignalSemaphores;
};

using PFN_vkGetInstanceProcAddr = PFN_vkVoidFunction (*)(VkInstance, const char*);
using PFN_vkCreateInstance = VkResult (*)(const VkInstanceCreateInfo*, const void*, VkInstance*);
using PFN_vkDestroyInstance = void (*)(VkInstance, const void*);
using PFN_vkEnumeratePhysicalDevices = VkResult (*)(VkInstance, uint32_t*, VkPhysicalDevice*);
using PFN_vkGetPhysicalDeviceProperties = void (*)(VkPhysicalDevice, VkPhysicalDeviceProperties*);
using PFN_vkGetPhysicalDeviceMemoryProperties = void (*)(VkPhysicalDevice, VkPhysicalDeviceMemoryProperties*);
using PFN_vkCreateDevice = VkResult (*)(VkPhysicalDevice, const VkDeviceCreateInfo*, const void*, VkDevice*);
using PFN_vkDestroyDevice = void (*)(VkDevice, const void*);
using PFN_vkGetDeviceQueue = void (*)(VkDevice, uint32_t, uint32_t, VkQueue*);
using PFN_vkCreateBuffer = VkResult (*)(VkDevice, const VkBufferCreateInfo*, const void*, VkBuffer*);
using PFN_vkDestroyBuffer = void (*)(VkDevice, VkBuffer, const void*);
using PFN_vkGetBufferMemoryRequirements = void (*)(VkDevice, VkBuffer, VkMemoryRequirements*);
using PFN_vkAllocateMemory = VkResult (*)(VkDevice, const VkMemoryAllocateInfo*, const void*, VkDeviceMemory*);
using PFN_vkFreeMemory = void (*)(VkDevice, VkDeviceMemory, const void*);
using PFN_vkBindBufferMemory = VkResult (*)(VkDevice, VkBuffer, VkDeviceMemory, VkDeviceSize);
using PFN_vkMapMemory = VkResult (*)(VkDevice, VkDeviceMemory, VkDeviceSize, VkDeviceSize, VkFlags, void**);
using PFN_vkUnmapMemory = void (*)(VkDevice, VkDeviceMemory);
using PFN_vkCreateCommandPool = VkResult (*)(VkDevice, const VkCommandPoolCreateInfo*, const void*, VkCommandPool*);
using PFN_vkDestroyCommandPool = void (*)(VkDevice, VkCommandPool, const void*);
using PFN_vkAllocateCommandBuffers = VkResult (*)(VkDevice, const VkCommandBufferAllocateInfo*, VkCommandBuffer*);
using PFN_vkBeginCommandBuffer = VkResult (*)(VkCommandBuffer, const VkCommandBufferBeginInfo*);
using PFN_vkEndCommandBuffer = VkResult (*)(VkCommandBuffer);
using PFN_vkCmdFillBuffer = void (*)(VkCommandBuffer, VkBuffer, VkDeviceSize, VkDeviceSize, uint32_t);
using PFN_vkQueueSubmit = VkResult (*)(VkQueue, uint32_t, const VkSubmitInfo*, VkFence);
using PFN_vkQueueWaitIdle = VkResult (*)(VkQueue);

inline void copy_str(char* dst, uint32_t cap, const char* src) {
  uint32_t i = 0;
  while (src[i] != '\0' && i + 1 < cap) {
    dst[i] = src[i];
    ++i;
  }
  dst[i] = '\0';
}

} // namespace

PanvkProbeResult probe_panvk_hardware(uint64_t (*now_ns_fn)()) {
  PanvkProbeResult res{};

  void* lib = dlopen("libvulkan_panfrost.so", kRtldNow | kRtldLocal);
  if (!lib) {
    copy_str(res.error_step, sizeof(res.error_step), "dlopen");
    return res;
  }
  res.dlopen_ok = true;

  auto get_proc = reinterpret_cast<PFN_vkGetInstanceProcAddr>(dlsym(lib, "vk_icdGetInstanceProcAddr"));
  if (!get_proc) {
    copy_str(res.error_step, sizeof(res.error_step), "dlsym_icd");
    dlclose(lib);
    return res;
  }
  res.icd_ok = true;

  auto vkCreateInstance = reinterpret_cast<PFN_vkCreateInstance>(get_proc(nullptr, "vkCreateInstance"));
  if (!vkCreateInstance) {
    copy_str(res.error_step, sizeof(res.error_step), "vkCreateInstance_sym");
    dlclose(lib);
    return res;
  }

  VkApplicationInfo app_info{};
  app_info.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
  app_info.pApplicationName = "b0lt";
  app_info.applicationVersion = 1;
  app_info.pEngineName = "b0lt";
  app_info.engineVersion = 1;
  app_info.apiVersion = (1u << 22) | (3u << 12); // Vulkan 1.3

  VkInstanceCreateInfo inst_ci{};
  inst_ci.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
  inst_ci.pApplicationInfo = &app_info;

  VkInstance inst = nullptr;
  res.last_vk_result = vkCreateInstance(&inst_ci, nullptr, &inst);
  if (res.last_vk_result != VK_SUCCESS || !inst) {
    copy_str(res.error_step, sizeof(res.error_step), "vkCreateInstance");
    dlclose(lib);
    return res;
  }
  res.instance_ok = true;

  auto vkDestroyInstance = reinterpret_cast<PFN_vkDestroyInstance>(get_proc(inst, "vkDestroyInstance"));
  auto vkEnumPhys = reinterpret_cast<PFN_vkEnumeratePhysicalDevices>(get_proc(inst, "vkEnumeratePhysicalDevices"));
  auto vkGetProps = reinterpret_cast<PFN_vkGetPhysicalDeviceProperties>(get_proc(inst, "vkGetPhysicalDeviceProperties"));
  auto vkGetMemProps = reinterpret_cast<PFN_vkGetPhysicalDeviceMemoryProperties>(get_proc(inst, "vkGetPhysicalDeviceMemoryProperties"));
  auto vkCreateDevice = reinterpret_cast<PFN_vkCreateDevice>(get_proc(inst, "vkCreateDevice"));
  auto vkDestroyDevice = reinterpret_cast<PFN_vkDestroyDevice>(get_proc(inst, "vkDestroyDevice"));
  auto vkGetDeviceQueue = reinterpret_cast<PFN_vkGetDeviceQueue>(get_proc(inst, "vkGetDeviceQueue"));
  auto vkCreateBuffer = reinterpret_cast<PFN_vkCreateBuffer>(get_proc(inst, "vkCreateBuffer"));
  auto vkDestroyBuffer = reinterpret_cast<PFN_vkDestroyBuffer>(get_proc(inst, "vkDestroyBuffer"));
  auto vkGetBufMemReq = reinterpret_cast<PFN_vkGetBufferMemoryRequirements>(get_proc(inst, "vkGetBufferMemoryRequirements"));
  auto vkAllocMem = reinterpret_cast<PFN_vkAllocateMemory>(get_proc(inst, "vkAllocateMemory"));
  auto vkFreeMem = reinterpret_cast<PFN_vkFreeMemory>(get_proc(inst, "vkFreeMemory"));
  auto vkBindBufMem = reinterpret_cast<PFN_vkBindBufferMemory>(get_proc(inst, "vkBindBufferMemory"));
  auto vkMapMem = reinterpret_cast<PFN_vkMapMemory>(get_proc(inst, "vkMapMemory"));
  auto vkUnmapMem = reinterpret_cast<PFN_vkUnmapMemory>(get_proc(inst, "vkUnmapMemory"));
  auto vkCreateCmdPool = reinterpret_cast<PFN_vkCreateCommandPool>(get_proc(inst, "vkCreateCommandPool"));
  auto vkDestroyCmdPool = reinterpret_cast<PFN_vkDestroyCommandPool>(get_proc(inst, "vkDestroyCommandPool"));
  auto vkAllocCmdBufs = reinterpret_cast<PFN_vkAllocateCommandBuffers>(get_proc(inst, "vkAllocateCommandBuffers"));
  auto vkBeginCmd = reinterpret_cast<PFN_vkBeginCommandBuffer>(get_proc(inst, "vkBeginCommandBuffer"));
  auto vkEndCmd = reinterpret_cast<PFN_vkEndCommandBuffer>(get_proc(inst, "vkEndCommandBuffer"));
  auto vkCmdFill = reinterpret_cast<PFN_vkCmdFillBuffer>(get_proc(inst, "vkCmdFillBuffer"));
  auto vkQueueSubmit = reinterpret_cast<PFN_vkQueueSubmit>(get_proc(inst, "vkQueueSubmit"));
  auto vkQueueWaitIdle = reinterpret_cast<PFN_vkQueueWaitIdle>(get_proc(inst, "vkQueueWaitIdle"));

  uint32_t dev_count = 0;
  VkPhysicalDevice phys_devs[4] = {};
  res.last_vk_result = vkEnumPhys(inst, &dev_count, nullptr);
  if (res.last_vk_result != VK_SUCCESS || dev_count == 0) {
    copy_str(res.error_step, sizeof(res.error_step), "enum_phys");
    vkDestroyInstance(inst, nullptr);
    dlclose(lib);
    return res;
  }
  if (dev_count > 4) dev_count = 4;
  res.last_vk_result = vkEnumPhys(inst, &dev_count, phys_devs);
  VkPhysicalDevice phys = phys_devs[0];

  alignas(16) VkPhysicalDeviceProperties props{};
  vkGetProps(phys, &props);
  res.api_major = (props.apiVersion >> 22) & 0x7Fu;
  res.api_minor = (props.apiVersion >> 12) & 0x3FFu;
  res.api_patch = props.apiVersion & 0xFFFu;
  res.vendor_id = props.vendorID;
  res.device_id = props.deviceID;
  copy_str(res.device_name, sizeof(res.device_name), props.deviceName);

  float prio = 1.0f;
  VkDeviceQueueCreateInfo qci{};
  qci.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
  qci.queueFamilyIndex = 0;
  qci.queueCount = 1;
  qci.pQueuePriorities = &prio;

  VkDeviceCreateInfo dci{};
  dci.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
  dci.queueCreateInfoCount = 1;
  dci.pQueueCreateInfos = &qci;

  VkDevice dev = nullptr;
  res.last_vk_result = vkCreateDevice(phys, &dci, nullptr, &dev);
  if (res.last_vk_result != VK_SUCCESS || !dev) {
    copy_str(res.error_step, sizeof(res.error_step), "vkCreateDevice");
    vkDestroyInstance(inst, nullptr);
    dlclose(lib);
    return res;
  }
  res.device_ok = true;

  VkQueue queue = nullptr;
  vkGetDeviceQueue(dev, 0, 0, &queue);

  constexpr uint32_t kNumDwords = 1024;
  constexpr VkDeviceSize kBufBytes = kNumDwords * sizeof(uint32_t);
  VkBufferCreateInfo bci{};
  bci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
  bci.size = kBufBytes;
  bci.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;

  VkBuffer buf = 0;
  res.last_vk_result = vkCreateBuffer(dev, &bci, nullptr, &buf);
  VkMemoryRequirements mem_req{};
  if (res.last_vk_result == VK_SUCCESS) vkGetBufMemReq(dev, buf, &mem_req);

  VkPhysicalDeviceMemoryProperties mem_props{};
  vkGetMemProps(phys, &mem_props);
  uint32_t mem_idx = 0xFFFFFFFFu;
  const VkFlags want = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
  for (uint32_t i = 0; i < mem_props.memoryTypeCount; ++i) {
    if ((mem_req.memoryTypeBits & (1u << i)) &&
        ((mem_props.memoryTypes[i].propertyFlags & want) == want)) {
      mem_idx = i;
      break;
    }
  }

  VkDeviceMemory mem = 0;
  if (res.last_vk_result == VK_SUCCESS && mem_idx != 0xFFFFFFFFu) {
    VkMemoryAllocateInfo mai{};
    mai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    mai.allocationSize = mem_req.size;
    mai.memoryTypeIndex = mem_idx;
    res.last_vk_result = vkAllocMem(dev, &mai, nullptr, &mem);
    if (res.last_vk_result == VK_SUCCESS) {
      res.last_vk_result = vkBindBufMem(dev, buf, mem, 0);
    }
  } else if (res.last_vk_result == VK_SUCCESS) {
    copy_str(res.error_step, sizeof(res.error_step), "no_host_vis_mem");
    res.last_vk_result = -1;
  }

  VkCommandPool pool = 0;
  VkCommandBuffer cmd = nullptr;
  if (res.last_vk_result == VK_SUCCESS) {
    VkCommandPoolCreateInfo pci{};
    pci.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pci.queueFamilyIndex = 0;
    res.last_vk_result = vkCreateCmdPool(dev, &pci, nullptr, &pool);
  }
  if (res.last_vk_result == VK_SUCCESS) {
    VkCommandBufferAllocateInfo cai{};
    cai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    cai.commandPool = pool;
    cai.level = 0;
    cai.commandBufferCount = 1;
    res.last_vk_result = vkAllocCmdBufs(dev, &cai, &cmd);
  }

  constexpr uint32_t kMagicPattern = 0xB017CAFEu;
  if (res.last_vk_result == VK_SUCCESS) {
    VkCommandBufferBeginInfo bi{};
    bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    res.last_vk_result = vkBeginCmd(cmd, &bi);
    if (res.last_vk_result == VK_SUCCESS) {
      vkCmdFill(cmd, buf, 0, kBufBytes, kMagicPattern);
      res.last_vk_result = vkEndCmd(cmd);
    }
  }

  if (res.last_vk_result == VK_SUCCESS) {
    VkSubmitInfo si{};
    si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    si.commandBufferCount = 1;
    si.pCommandBuffers = &cmd;
    const uint64_t t0 = now_ns_fn ? now_ns_fn() : 0;
    res.last_vk_result = vkQueueSubmit(queue, 1, &si, 0);
    if (res.last_vk_result == VK_SUCCESS) {
      res.last_vk_result = vkQueueWaitIdle(queue);
    }
    const uint64_t t1 = now_ns_fn ? now_ns_fn() : 0;
    if (t1 > t0) res.gpu_submit_us = (t1 - t0) / 1000ull;
  }

  if (res.last_vk_result == VK_SUCCESS) {
    void* mapped = nullptr;
    res.last_vk_result = vkMapMem(dev, mem, 0, kBufBytes, 0, &mapped);
    if (res.last_vk_result == VK_SUCCESS && mapped) {
      const auto* dwords = reinterpret_cast<const uint32_t*>(mapped);
      uint32_t ok_count = 0;
      for (uint32_t i = 0; i < kNumDwords; ++i) {
        if (dwords[i] == kMagicPattern) ++ok_count;
      }
      res.verified_dwords = ok_count;
      res.readback_sample = dwords[0];
      res.gpu_exec_ok = (ok_count == kNumDwords);
      vkUnmapMem(dev, mem);
    }
  } else if (res.error_step[0] == '\0') {
    copy_str(res.error_step, sizeof(res.error_step), "vk_cmd_exec");
  }

  if (pool) vkDestroyCmdPool(dev, pool, nullptr);
  if (buf) vkDestroyBuffer(dev, buf, nullptr);
  if (mem) vkFreeMem(dev, mem, nullptr);
  vkDestroyDevice(dev, nullptr);
  vkDestroyInstance(inst, nullptr);
  dlclose(lib);
  return res;
}

} // namespace b0lt::panvk
