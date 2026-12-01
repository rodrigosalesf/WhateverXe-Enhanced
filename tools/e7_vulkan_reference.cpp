// E7.1 Linux reference: compare direct and indirect Vulkan dispatch, never Metal certification.
#include <vulkan/vulkan.h>
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <vector>

[[noreturn]] static void fail(const char *message) {
    std::cerr << message << '\n';
    std::exit(1); // Do not destroy in-flight Vulkan objects after a timeout.
}
static void check(VkResult result, const char *stage) {
    if (result != VK_SUCCESS) {
        std::cerr << stage << ": VkResult " << result << '\n';
        fail("reference test failed");
    }
}
static std::vector<uint32_t> shader(const char *path) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    const auto size = in.tellg();
    if (!in || size < 20 || size > 1048576 || size % 4 != 0) fail("invalid SPIR-V input size");
    std::vector<uint32_t> words(static_cast<size_t>(size) / 4);
    in.seekg(0);
    if (!in.read(reinterpret_cast<char *>(words.data()), static_cast<std::streamsize>(size))
        || words[0] != 0x07230203U) fail("invalid SPIR-V input");
    return words;
}
int main(int argc, char **argv) {
    if (argc != 4 || (std::string(argv[1]) != "--intel-46a3" &&
                      std::string(argv[1]) != "--software-control")) {
        std::cerr << "Usage: e7_vulkan_reference --intel-46a3|--software-control baseline.spv equivalent.spv\n";
        return 2;
    }
    const bool software = std::string(argv[1]) == "--software-control";
    const auto first = shader(argv[2]), second = shader(argv[3]);
    if (first == second) fail("shader inputs must be distinct");
    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.pApplicationName = "WEX E7 Linux reference";
    app.apiVersion = VK_API_VERSION_1_1;
    VkInstanceCreateInfo ici{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ici.pApplicationInfo = &app;
    VkInstance instance{};
    check(vkCreateInstance(&ici, nullptr, &instance), "instance");
    uint32_t count = 0;
    check(vkEnumeratePhysicalDevices(instance, &count, nullptr), "device count");
    if (!count || count > 64) fail("no bounded physical device list");
    std::vector<VkPhysicalDevice> devices(count);
    check(vkEnumeratePhysicalDevices(instance, &count, devices.data()), "devices");
    VkPhysicalDevice physical{};
    VkPhysicalDeviceProperties props{};
    for (uint32_t i = 0; i < count; ++i) {
        VkPhysicalDeviceProperties p{};
        vkGetPhysicalDeviceProperties(devices[i], &p);
        const bool matches = software ? p.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU :
            p.vendorID == 0x8086 && p.deviceID == 0x46a3 &&
            p.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU;
        if (!matches) continue;
        if (physical) fail("ambiguous target device");
        physical = devices[i]; props = p;
    }
    if (!physical) fail("requested target absent; no fallback");
    if (props.apiVersion < VK_API_VERSION_1_1) fail("Vulkan 1.1 required");
    std::cout << "mode=" << (software ? "software-control" : "physical-intel-46a3")
              << " vendor=0x" << std::hex << props.vendorID << " device=0x" << props.deviceID
              << std::dec << " name=" << props.deviceName << " driverVersion=" << props.driverVersion << std::endl;
    uint32_t families = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(physical, &families, nullptr);
    if (!families || families > 128) fail("invalid queue family count");
    std::vector<VkQueueFamilyProperties> qp(families);
    vkGetPhysicalDeviceQueueFamilyProperties(physical, &families, qp.data());
    uint32_t family = families;
    for (uint32_t i = 0; i < families; ++i)
        if (qp[i].queueCount && (qp[i].queueFlags & VK_QUEUE_COMPUTE_BIT)) { family = i; break; }
    if (family == families) fail("no compute queue");
    const float priority = 1.0f;
    VkDeviceQueueCreateInfo qci{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    qci.queueFamilyIndex = family; qci.queueCount = 1; qci.pQueuePriorities = &priority;
    VkDeviceCreateInfo dci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    dci.queueCreateInfoCount = 1; dci.pQueueCreateInfos = &qci;
    VkDevice dev{};
    check(vkCreateDevice(physical, &dci, nullptr, &dev), "device");
    VkQueue queue{}; vkGetDeviceQueue(dev, family, 0, &queue);
    constexpr VkDeviceSize dataBytes = 16 * sizeof(uint32_t);
    constexpr VkDeviceSize bytes = dataBytes + sizeof(VkDispatchIndirectCommand);
    VkBufferCreateInfo bci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bci.size = bytes; bci.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT;
    bci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    VkBuffer buffer{}; check(vkCreateBuffer(dev, &bci, nullptr, &buffer), "buffer");
    VkMemoryRequirements req{}; vkGetBufferMemoryRequirements(dev, buffer, &req);
    if (req.size < bytes || req.size > 16777216) fail("unexpected buffer requirement");
    VkPhysicalDeviceMemoryProperties mp{}; vkGetPhysicalDeviceMemoryProperties(physical, &mp);
    uint32_t memType = mp.memoryTypeCount;
    constexpr auto flags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    for (uint32_t i = 0; i < mp.memoryTypeCount; ++i)
        if ((req.memoryTypeBits & (1u << i)) && (mp.memoryTypes[i].propertyFlags & flags) == flags) {
            memType = i; break;
        }
    if (memType == mp.memoryTypeCount) fail("no host coherent memory; no fallback");
    VkMemoryAllocateInfo mai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    mai.allocationSize = req.size; mai.memoryTypeIndex = memType;
    VkDeviceMemory memory{}; check(vkAllocateMemory(dev, &mai, nullptr, &memory), "memory");
    check(vkBindBufferMemory(dev, buffer, memory, 0), "bind memory");
    void *mapped{}; check(vkMapMemory(dev, memory, 0, bytes, 0, &mapped), "map");
    auto *words = static_cast<uint32_t *>(mapped);
    VkDescriptorSetLayoutBinding binding{};
    binding.binding = 0; binding.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    binding.descriptorCount = 1; binding.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    VkDescriptorSetLayoutCreateInfo slci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    slci.bindingCount = 1; slci.pBindings = &binding;
    VkDescriptorSetLayout setLayout{};
    check(vkCreateDescriptorSetLayout(dev, &slci, nullptr, &setLayout), "descriptor layout");
    VkPipelineLayoutCreateInfo plci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    plci.setLayoutCount = 1; plci.pSetLayouts = &setLayout;
    VkPipelineLayout layout{}; check(vkCreatePipelineLayout(dev, &plci, nullptr, &layout), "pipeline layout");
    VkDescriptorPoolSize poolSize{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1};
    VkDescriptorPoolCreateInfo dpci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    dpci.maxSets = 1; dpci.poolSizeCount = 1; dpci.pPoolSizes = &poolSize;
    VkDescriptorPool pool{}; check(vkCreateDescriptorPool(dev, &dpci, nullptr, &pool), "descriptor pool");
    VkDescriptorSetAllocateInfo dsai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    dsai.descriptorPool = pool; dsai.descriptorSetCount = 1; dsai.pSetLayouts = &setLayout;
    VkDescriptorSet set{}; check(vkAllocateDescriptorSets(dev, &dsai, &set), "descriptor set");
    VkDescriptorBufferInfo dbi{buffer, 0, dataBytes};
    VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    write.dstSet = set; write.dstBinding = 0; write.descriptorCount = 1;
    write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; write.pBufferInfo = &dbi;
    vkUpdateDescriptorSets(dev, 1, &write, 0, nullptr);
    VkCommandPoolCreateInfo cpci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    cpci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT; cpci.queueFamilyIndex = family;
    VkCommandPool commands{}; check(vkCreateCommandPool(dev, &cpci, nullptr, &commands), "command pool");
    VkCommandBufferAllocateInfo cbai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    cbai.commandPool = commands; cbai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY; cbai.commandBufferCount = 1;
    VkCommandBuffer cmd{}; check(vkAllocateCommandBuffers(dev, &cbai, &cmd), "command buffer");
    VkFenceCreateInfo fci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    VkFence fence{}; check(vkCreateFence(dev, &fci, nullptr, &fence), "fence");
    VkPipelineCacheCreateInfo cacheInfo{VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO};
    VkPipelineCache cache{}; check(vkCreatePipelineCache(dev, &cacheInfo, nullptr, &cache), "pipeline cache");
    auto makePipeline = [&](const std::vector<uint32_t> &code) {
        VkShaderModuleCreateInfo smci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        smci.codeSize = code.size() * 4; smci.pCode = code.data();
        VkShaderModule module{}; check(vkCreateShaderModule(dev, &smci, nullptr, &module), "shader module");
        VkComputePipelineCreateInfo ci{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
        ci.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        ci.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT; ci.stage.module = module; ci.stage.pName = "main";
        ci.layout = layout;
        VkPipeline p{}; check(vkCreateComputePipelines(dev, cache, 1, &ci, nullptr, &p), "compute pipeline");
        vkDestroyShaderModule(dev, module, nullptr);
        return p;
    };
    auto run = [&](VkPipeline p, bool indirect, const char *variant) {
        std::fill_n(words, 16, UINT32_MAX); words[16] = 16; words[17] = 1; words[18] = 1;
        check(vkResetFences(dev, 1, &fence), "reset fence");
        check(vkResetCommandBuffer(cmd, 0), "reset command buffer");
        VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        check(vkBeginCommandBuffer(cmd, &begin), "begin command");
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, p);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, layout, 0, 1, &set, 0, nullptr);
        if (indirect) vkCmdDispatchIndirect(cmd, buffer, dataBytes); else vkCmdDispatch(cmd, 16, 1, 1);
        VkMemoryBarrier barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        barrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT; barrier.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_HOST_BIT,
                             0, 1, &barrier, 0, nullptr, 0, nullptr);
        check(vkEndCommandBuffer(cmd), "end command");
        VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        submit.commandBufferCount = 1; submit.pCommandBuffers = &cmd;
        check(vkQueueSubmit(queue, 1, &submit, fence), "submit");
        check(vkWaitForFences(dev, 1, &fence, VK_TRUE, 5000000000ULL), "bounded wait");
        for (uint32_t i = 0; i < 16; ++i)
            if (words[i] != i * 19u + 7u) fail("incorrect output");
        if (words[16] != 16 || words[17] != 1 || words[18] != 1) fail("indirect args modified");
        std::cout << variant << ' ' << (indirect ? "indirect" : "direct") << " output=PASS\n";
    };
    auto p = makePipeline(first);
    run(p, false, "baseline"); run(p, true, "baseline");
    vkDestroyPipeline(dev, p, nullptr);
    size_t size = 0; check(vkGetPipelineCacheData(dev, cache, &size, nullptr), "cache size");
    if (size < 32 || size > 16777216) fail("invalid pipeline cache size");
    std::vector<unsigned char> blob(size);
    check(vkGetPipelineCacheData(dev, cache, &size, blob.data()), "cache data");
    vkDestroyPipelineCache(dev, cache, nullptr);
    cacheInfo.initialDataSize = size; cacheInfo.pInitialData = blob.data();
    check(vkCreatePipelineCache(dev, &cacheInfo, nullptr, &cache), "reload pipeline cache");
    p = makePipeline(first); run(p, false, "reloaded-baseline"); vkDestroyPipeline(dev, p, nullptr);
    p = makePipeline(second); run(p, false, "equivalent"); run(p, true, "equivalent");
    vkDestroyPipeline(dev, p, nullptr);
    std::cout << "cache_roundtrip=PASS cache_bytes=" << size << " strict_hit=NOT_TESTED\n";
    vkDestroyPipelineCache(dev, cache, nullptr);
    vkDestroyFence(dev, fence, nullptr); vkDestroyCommandPool(dev, commands, nullptr);
    vkDestroyDescriptorPool(dev, pool, nullptr); vkDestroyPipelineLayout(dev, layout, nullptr);
    vkDestroyDescriptorSetLayout(dev, setLayout, nullptr); vkUnmapMemory(dev, memory);
    vkDestroyBuffer(dev, buffer, nullptr); vkFreeMemory(dev, memory, nullptr);
    vkDestroyDevice(dev, nullptr); vkDestroyInstance(instance, nullptr);
    return 0;
}
