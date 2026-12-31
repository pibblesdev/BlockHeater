// Runs sha256d.comp through Vulkan. On the PS5 the driver (RADV) is linked in and there is no loader.
#include "gpu.h"
#include <stdio.h>
#include <string.h>
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>

static const uint32_t shader[] = {
#include "sha256d.inc"
};
#ifdef __PROSPERO__
VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL vk_icdGetInstanceProcAddr(VkInstance, const char *);
#define get_proc vk_icdGetInstanceProcAddr
#else
VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL vkGetInstanceProcAddr(VkInstance, const char *);
#define get_proc vkGetInstanceProcAddr
#endif

#define FUNCS(X) X(DestroyInstance) X(EnumeratePhysicalDevices) X(GetPhysicalDeviceProperties) \
    X(GetPhysicalDeviceQueueFamilyProperties) X(GetPhysicalDeviceMemoryProperties) X(CreateDevice) X(DestroyDevice) \
    X(GetDeviceQueue) X(CreateBuffer) X(DestroyBuffer) X(GetBufferMemoryRequirements) X(AllocateMemory) X(FreeMemory) \
    X(BindBufferMemory) X(MapMemory) X(CreateShaderModule) X(DestroyShaderModule) X(CreateDescriptorSetLayout) \
    X(DestroyDescriptorSetLayout) X(CreatePipelineLayout) X(DestroyPipelineLayout) X(CreateComputePipelines) \
    X(DestroyPipeline) X(CreateDescriptorPool) X(DestroyDescriptorPool) X(AllocateDescriptorSets) X(UpdateDescriptorSets) \
    X(CreateCommandPool) X(DestroyCommandPool) X(AllocateCommandBuffers) X(ResetCommandBuffer) X(BeginCommandBuffer) \
    X(EndCommandBuffer) X(CmdBindPipeline) X(CmdBindDescriptorSets) X(CmdPushConstants) X(CmdDispatch) \
    X(CmdPipelineBarrier) X(CreateFence) X(DestroyFence) X(ResetFences) X(WaitForFences) X(QueueSubmit) X(DeviceWaitIdle)
#define DECLARE(n) static PFN_vk##n vk##n;
FUNCS(DECLARE)

static VkInstance instance;
static VkDevice device;
static VkQueue queue;
static VkBuffer buffer;
static VkDeviceMemory memory;
static volatile uint32_t *found_map;
static VkShaderModule module;
static VkDescriptorSetLayout set_layout;
static VkPipelineLayout layout;
static VkPipeline pipeline;
static VkDescriptorPool desc_pool;
static VkDescriptorSet set;
static VkCommandPool cmd_pool;
static VkCommandBuffer cmd;
static VkFence fence;
static char name[VK_MAX_PHYSICAL_DEVICE_NAME_SIZE], error[128];

const char *gpu_name(void) { return name; }
const char *gpu_error(void) { return error; }
static bool try(VkResult r, const char *what) {
    if (r != VK_SUCCESS) snprintf(error, sizeof error, "%s failed (%d)", what, r);
    return r == VK_SUCCESS;
}
#define TRY(call) do { if (!try(vk##call, #call)) return false; } while (0)

bool gpu_open(void) {
    PFN_vkCreateInstance create = (PFN_vkCreateInstance)get_proc(NULL, "vkCreateInstance");
    VkApplicationInfo app = {.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO, .pApplicationName = "BlockHeater", .apiVersion = VK_API_VERSION_1_1};
    VkInstanceCreateInfo ici = {.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &app};
    if (!create || !try(create(&ici, NULL, &instance), "CreateInstance")) return false;
#define LOAD(n) if (!(vk##n = (PFN_vk##n)get_proc(instance, "vk" #n))) { snprintf(error, sizeof error, "missing vk" #n); return false; }
    FUNCS(LOAD)

    VkPhysicalDevice phys;
    uint32_t n = 1;
    VkResult r = vkEnumeratePhysicalDevices(instance, &n, &phys);
    if ((r != VK_SUCCESS && r != VK_INCOMPLETE) || n == 0) { snprintf(error, sizeof error, "no GPU (%d)", r); return false; }
    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(phys, &props);
    snprintf(name, sizeof name, "%s", props.deviceName);
    VkQueueFamilyProperties fam[8];
    uint32_t nf = 8, family = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(phys, &nf, fam);
    while (family < nf && !(fam[family].queueFlags & VK_QUEUE_COMPUTE_BIT)) family++;
    if (family == nf) { snprintf(error, sizeof error, "no compute queue"); return false; }
    float prio = 1;
    VkDeviceQueueCreateInfo qci = {.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueFamilyIndex = family, .queueCount = 1, .pQueuePriorities = &prio};
    VkDeviceCreateInfo dci = {.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, .queueCreateInfoCount = 1, .pQueueCreateInfos = &qci};
    TRY(CreateDevice(phys, &dci, NULL, &device));
    vkGetDeviceQueue(device, family, 0, &queue);

    VkBufferCreateInfo bci = {.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = 4 * (1 + GPU_FOUND_MAX), .usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT};
    TRY(CreateBuffer(device, &bci, NULL, &buffer));
    VkMemoryRequirements req;
    vkGetBufferMemoryRequirements(device, buffer, &req);
    VkPhysicalDeviceMemoryProperties mp;
    vkGetPhysicalDeviceMemoryProperties(phys, &mp);
    const VkMemoryPropertyFlags want = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    uint32_t type = 0;
    while (type < mp.memoryTypeCount && !((req.memoryTypeBits >> type & 1) && (mp.memoryTypes[type].propertyFlags & want) == want)) type++;
    if (type == mp.memoryTypeCount) { snprintf(error, sizeof error, "no shared memory type"); return false; }
    VkMemoryAllocateInfo mai = {.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = req.size, .memoryTypeIndex = type};
    TRY(AllocateMemory(device, &mai, NULL, &memory));
    TRY(BindBufferMemory(device, buffer, memory, 0));
    TRY(MapMemory(device, memory, 0, VK_WHOLE_SIZE, 0, (void **)&found_map));

    VkShaderModuleCreateInfo smi = {.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = sizeof shader, .pCode = shader};
    TRY(CreateShaderModule(device, &smi, NULL, &module));
    VkDescriptorSetLayoutBinding bind = {.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, .descriptorCount = 1, .stageFlags = VK_SHADER_STAGE_COMPUTE_BIT};
    VkDescriptorSetLayoutCreateInfo dli = {.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, .bindingCount = 1, .pBindings = &bind};
    TRY(CreateDescriptorSetLayout(device, &dli, NULL, &set_layout));
    VkPushConstantRange push = {.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT, .size = sizeof(struct job)};
    VkPipelineLayoutCreateInfo pli = {.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, .setLayoutCount = 1, .pSetLayouts = &set_layout, .pushConstantRangeCount = 1, .pPushConstantRanges = &push};
    TRY(CreatePipelineLayout(device, &pli, NULL, &layout));
    VkComputePipelineCreateInfo cpi = {.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO, .layout = layout,
        .stage = {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_COMPUTE_BIT, .module = module, .pName = "main"}};
    TRY(CreateComputePipelines(device, VK_NULL_HANDLE, 1, &cpi, NULL, &pipeline));

    VkDescriptorPoolSize size = {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1};
    VkDescriptorPoolCreateInfo dpi = {.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, .maxSets = 1, .poolSizeCount = 1, .pPoolSizes = &size};
    TRY(CreateDescriptorPool(device, &dpi, NULL, &desc_pool));
    VkDescriptorSetAllocateInfo dai = {.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, .descriptorPool = desc_pool, .descriptorSetCount = 1, .pSetLayouts = &set_layout};
    TRY(AllocateDescriptorSets(device, &dai, &set));
    VkDescriptorBufferInfo dbi = {buffer, 0, VK_WHOLE_SIZE};
    VkWriteDescriptorSet write = {.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = set, .descriptorCount = 1, .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, .pBufferInfo = &dbi};
    vkUpdateDescriptorSets(device, 1, &write, 0, NULL);

    VkCommandPoolCreateInfo cpo = {.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, .queueFamilyIndex = family};
    TRY(CreateCommandPool(device, &cpo, NULL, &cmd_pool));
    VkCommandBufferAllocateInfo cai = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = cmd_pool, .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY, .commandBufferCount = 1};
    TRY(AllocateCommandBuffers(device, &cai, &cmd));
    VkFenceCreateInfo fci = {.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    TRY(CreateFence(device, &fci, NULL, &fence));
    return true;
}

bool gpu_scan(const struct job *j, unsigned steps, uint32_t nonces[GPU_FOUND_MAX], uint32_t *found) {
    struct job job = *j;
    found_map[0] = 0;
    TRY(ResetCommandBuffer(cmd, 0));
    VkCommandBufferBeginInfo begin = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
    TRY(BeginCommandBuffer(cmd, &begin));
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, layout, 0, 1, &set, 0, NULL);
    for (unsigned i = 0; i < steps; i++, job.base += GPU_STEP) {
        vkCmdPushConstants(cmd, layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof job, &job);
        vkCmdDispatch(cmd, GPU_STEP / 256, 1, 1);
    }
    VkMemoryBarrier host = {.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT, .dstAccessMask = VK_ACCESS_HOST_READ_BIT};
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &host, 0, NULL, 0, NULL);
    TRY(EndCommandBuffer(cmd));
    TRY(ResetFences(device, 1, &fence));
    VkSubmitInfo submit = {.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &cmd};
    TRY(QueueSubmit(queue, 1, &submit, fence));
    TRY(WaitForFences(device, 1, &fence, VK_TRUE, 10000000000ull));
    *found = found_map[0];
    for (uint32_t i = 0; i < *found && i < GPU_FOUND_MAX; i++) nonces[i] = found_map[1 + i];
    return true;
}

void gpu_close(void) {
    if (device) {
        vkDeviceWaitIdle(device);
        vkDestroyFence(device, fence, NULL);
        vkDestroyCommandPool(device, cmd_pool, NULL);
        vkDestroyDescriptorPool(device, desc_pool, NULL);
        vkDestroyPipeline(device, pipeline, NULL);
        vkDestroyPipelineLayout(device, layout, NULL);
        vkDestroyDescriptorSetLayout(device, set_layout, NULL);
        vkDestroyShaderModule(device, module, NULL);
        vkDestroyBuffer(device, buffer, NULL);
        vkFreeMemory(device, memory, NULL);
        vkDestroyDevice(device, NULL);
    }
    if (instance) vkDestroyInstance(instance, NULL);
    device = VK_NULL_HANDLE; instance = VK_NULL_HANDLE;
}
