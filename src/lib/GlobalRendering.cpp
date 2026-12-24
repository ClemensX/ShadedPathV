#include "mainheader.h"

using namespace std;

// some const definitions for validation and extension levels
const vector<const char*> validationLayers = {
    "VK_LAYER_KHRONOS_validation"
};

string GlobalRendering::getVulkanAPIString()
{
    uint32_t apiNumber;
    VkResult res = vkEnumerateInstanceVersion(&apiNumber);
    if (res != VK_SUCCESS) Error("Cannot call vulkan API");
    uint32_t major = VK_API_VERSION_MAJOR(apiNumber);
    uint32_t minor = VK_API_VERSION_MINOR(apiNumber);
    uint32_t patch = VK_API_VERSION_PATCH(apiNumber);
    uint32_t variant = VK_API_VERSION_VARIANT(apiNumber);
    stringstream vulkan_version;
    vulkan_version << "" << major << "." << minor << "." << patch;
    return vulkan_version.str();
}

void GlobalRendering::gatherDeviceInfos()
{
    //Log("gathering physical device capabilities.\n");
    uint32_t deviceCount = 0;
    vkEnumeratePhysicalDevices(vkInstance, &deviceCount, nullptr);
    if (deviceCount == 0) {
        Error("no physical vulkan device available");
    }
    std::vector<VkPhysicalDevice> devices(deviceCount);
    vkEnumeratePhysicalDevices(vkInstance, &deviceCount, devices.data());
    Log("Found " << deviceCount << " Vulkan - supported devices : " << std::endl);
    for (const auto& device : devices) {
        //VkPhysicalDeviceProperties properties{};
        VkPhysicalDeviceProperties2 properties2{};
        properties2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2;
        VkPhysicalDeviceFeatures2 features2{};
        features2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
        vkGetPhysicalDeviceProperties2(device, &properties2);
        vkGetPhysicalDeviceFeatures2(device, &features2);

        VkPhysicalDeviceMeshShaderPropertiesEXT meshShaderProperties = {};
        meshShaderProperties.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MESH_SHADER_PROPERTIES_EXT;
        properties2.pNext = &meshShaderProperties;

        vkGetPhysicalDeviceProperties2(device, &properties2);

        Log("Mesh Shader max output vertices: " << meshShaderProperties.maxMeshOutputVertices << endl);
        Log("Mesh Shader max output primitives: " << meshShaderProperties.maxMeshOutputPrimitives << endl);
        Log("Mesh Shader max workgroup count (do not generate more allMeshes at once): x " << meshShaderProperties.maxMeshWorkGroupCount[0]
            << " y " << meshShaderProperties.maxMeshWorkGroupCount[1]
            << " z " << meshShaderProperties.maxMeshWorkGroupCount[2]
            << endl);
        Log("Task Shader max workgroup count: x " << meshShaderProperties.maxTaskWorkGroupCount[0]
            << " y " << meshShaderProperties.maxTaskWorkGroupCount[1]
            << " z " << meshShaderProperties.maxTaskWorkGroupCount[2]
            << endl);
        //Log("Mesh Shader max output per vertex attributes: " << meshShaderProperties.maxMeshOutputVertexAttributes << endl);

        auto& properties = properties2.properties;
        DeviceInfo info;
        info.device = device;
        info.properties = properties2.properties;
        info.properties2 = properties2;
        info.meshShaderProperties = meshShaderProperties;
        info.features = features2.features;
        Log("  " << properties.deviceName << " API version: " << Util::decodeVulkanVersion(properties.apiVersion).c_str() << " driver version: " << Util::decodeVulkanVersion(properties.driverVersion).c_str() << " type: " << Util::decodeDeviceType(properties.deviceType) << endl);
        // get available device extensions:
        getDeviceExtensionSupport(device, &info.extensions);
        if (LIST_EXTENSIONS) {
            Log("  available device extensions:\n");
            for (const auto& extension : info.extensions) {
                Log("  " << extension << endl);
            }
        }
        info.suitable = isDeviceSuitable(info);
        deviceInfos.push_back(info);
    }
}

bool GlobalRendering::checkFeatureMeshShader(DeviceInfo& info)
{
    // check mesh support:
    // set extension details for mesh shader
    VkPhysicalDeviceMeshShaderFeaturesEXT meshFeatures = {};
    meshFeatures.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MESH_SHADER_FEATURES_EXT;
    meshFeatures.pNext = nullptr;
    VkPhysicalDeviceFeatures2 feature2{};
    feature2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
    feature2.pNext = &meshFeatures;
    vkGetPhysicalDeviceFeatures2(info.device, &feature2);
    VkPhysicalDeviceMeshShaderFeaturesEXT* meshSupport = (VkPhysicalDeviceMeshShaderFeaturesEXT*)feature2.pNext;
    //Log(meshSupport << endl);
    if (!meshSupport->meshShader || !meshSupport->taskShader) {
        Log("device does not support Mesh Shaders" << endl);
        Log("You might try not to enable Mesh Shader in app code by removing: engine->enableMeshShader()" << endl);
        return false;
    }
    return true;
}

bool GlobalRendering::checkFeatureCompressedTextures(DeviceInfo& info)
{
    // check compressed texture support:
    VkFormatProperties2 fp2{};
    fp2.sType = VK_STRUCTURE_TYPE_FORMAT_PROPERTIES_2;
    vkGetPhysicalDeviceFormatProperties2(info.device, VK_FORMAT_BC7_SRGB_BLOCK, &fp2);
    VkFormatProperties& fp = fp2.formatProperties;
    // 0x01d401
    VkFormatFeatureFlags flagsToCheck = VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT | VK_FORMAT_FEATURE_BLIT_SRC_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT | VK_FORMAT_FEATURE_TRANSFER_SRC_BIT | VK_FORMAT_FEATURE_TRANSFER_DST_BIT;
    if ((fp.linearTilingFeatures & flagsToCheck) == 0) {
        Log("WARNING: device does not support linearTilingFeatures. Some features using direct CPU image access might not work!" << endl);
        //return false;
    }
    if ((fp.optimalTilingFeatures & flagsToCheck) == 0) {
        Log("device does not support needed optimalTilingFeatures" << endl);
        return false;
    }
    return true;
}

bool GlobalRendering::checkFeatureDescriptorIndexSize(DeviceInfo& info)
{
    // check descriptor index size suitable for texture count:
    if (info.properties.limits.maxDescriptorSetSampledImages < TextureStore::UPPER_LIMIT_TEXTURE_COUNT) {
        Log("Device does not support enough texture slots in descriptors" << endl);
        return false;
    }
    return true;
}


bool GlobalRendering::checkFeatureShaderInt64(DeviceInfo& info)
{
    // check in64 feature to be able to address inside large mesh storage buffer
    if (!info.features.shaderInt64) {
        Log("Device does not support indexing with 64 bit (shaderInt64)" << endl);
        return false;
    }
    return true;
}

bool GlobalRendering::checkFeatureBindless64Buffer(DeviceInfo& info)
{
    // check mesh support:
    // set extension details for device addressing
    VkPhysicalDeviceBufferDeviceAddressFeatures bufferDeviceAddressFeatures{};
    bufferDeviceAddressFeatures.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_BUFFER_DEVICE_ADDRESS_FEATURES;
    VkPhysicalDeviceFeatures2 features2{};
    features2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
    features2.pNext = &bufferDeviceAddressFeatures;
    vkGetPhysicalDeviceFeatures2(info.device, &features2);
    if (bufferDeviceAddressFeatures.bufferDeviceAddress) {
        // Device supports buffer device address (bindless, 64-bit buffer access)
        return true;
    }
    else {
        // Not supported
        return false;
    }
}

bool GlobalRendering::checkFeatureSwapChain(VkPhysicalDevice physDevice)
{
    SwapChainSupportDetails swapChainSupport = querySwapChainSupport(physDevice);
    if (swapChainSupport.formats.empty() || swapChainSupport.presentModes.empty()) return false;
    return true;
}

bool GlobalRendering::isDeviceSuitable(DeviceInfo& info)
{
    // check device extensions support:
    for (const auto& extensionName : deviceExtensions) {
        if (std::find(info.extensions.begin(), info.extensions.end(), extensionName) == info.extensions.end()) {
            Log("WARNING:  " << info.properties.deviceName << " does not support required extension: " << extensionName << endl);
            return false;
        }
    }

    // check device features support:
    if (isExtensionAvailable(deviceExtensions, VK_EXT_MESH_SHADER_EXTENSION_NAME)) {
        if (!checkFeatureMeshShader(info)) return false;
    }
    if (!checkFeatureCompressedTextures(info)) return false;
    if (!checkFeatureDescriptorIndexSize(info)) return false;
    if (!checkFeatureShaderInt64(info)) return false;
    if (!checkFeatureBindless64Buffer(info)) return false;
    //if (!checkFeatureSwapChain(info)) return false;
    familyIndices = findQueueFamilies(info.device);
    if (!familyIndices.isComplete(true)) return false;

    return true;
}

void GlobalRendering::pickDevice()
{
    int fixedDeviceIndex = engine->getFixedPhysicalDeviceIndex();
    if (fixedDeviceIndex >= 0) {
        if (fixedDeviceIndex < deviceInfos.size()) {
            physicalDevice = deviceInfos[fixedDeviceIndex].device;
            globalDeviceInfo = deviceInfos[fixedDeviceIndex];
            Log("WARNING: Using fixed device without checking feature support: " << deviceInfos[fixedDeviceIndex].properties.deviceName << endl);
        } else {
            Error("Fixed device index out of range");
        }
        return;
    }
    for (auto& info : deviceInfos) {
        if (info.suitable) {
            physicalDevice = info.device;
            globalDeviceInfo = info;
            Log("Picked device: " << info.properties.deviceName << endl);
            return;
        }
    }
    Error("No suitable physical device found. You might consider using setFixedPhysicalDeviceIndex(0) to pre-select a device without feature support checking.");
}

void GlobalRendering::init()
{
    if (LIST_EXTENSIONS) {
        vector<string> instanceExtensionlist;
        getInstanceExtensionSupport(&instanceExtensionlist);
        Log("available Vulkan instance extensions:\n");
        for (const auto& extension : instanceExtensionlist) {
            Log("  " << extension << endl);
        }
    }
    initVulkanInstance();
    gatherDeviceInfos();
    // list needed extensions:
    Log("requested Vulkan instance extensions:" << endl)
        Util::printCStringList(instanceExtensions);
    Log("requested Vulkan device extensions:" << endl)
        Util::printCStringList(deviceExtensions);
    Log("suitable devices:\n");
    for (auto& info : deviceInfos) {
        if (info.suitable) {
            Log("  " << info.properties.deviceName << endl);
        }
    }
    pickDevice();
    //checkFeatureSwapChain(physicalDevice);
    // list queue properties:
    familyIndices = findQueueFamilies(physicalDevice, true);
    createLogicalDevice();
    createCommandPools();
    createTextureSampler();
    VkSemaphoreCreateInfo semaphoreInfo{};
    semaphoreInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    // binary is default

    if (vkCreateSemaphore(device, &semaphoreInfo, nullptr, &singleTimeCommandsSemaphore) != VK_SUCCESS) {
        Error("failed to create singleTimeCommandsSemaphore");
    }
    VkFenceCreateInfo fenceInfo{};
    fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT; // otherwise first wait() will wait forever

    if (vkCreateFence(device, &fenceInfo, nullptr, &queueSubmitFence) != VK_SUCCESS) {
        Error("failed to create inFlightFence for a frame");
    }
    engine->util.debugNameObjectFence(queueSubmitFence, "GlobalRendering.queueSubmitFence");
    createGPUMemoryChunk(engine->getMeshStorageSize());
    gpuMemory.createGPUMemoryChunk(engine->getMeshStorageSize());
}

void GlobalRendering::shutdown()
{
    samplerCache.destroy();
    if (queueSubmitFence != nullptr) {
        vkDestroyFence(device, queueSubmitFence, nullptr);
    }
    vkDestroySemaphore(device, singleTimeCommandsSemaphore, nullptr);
    for (int i = 0; i < engine->numWorkerThreads; i++) {
        auto& res = workerThreadResources[i];
        vkDestroyCommandPool(device, res.commandPool, nullptr);
    }
    vkDestroyCommandPool(device, commandPool, nullptr);
    vkDestroyCommandPool(device, commandPoolTransfer, nullptr);
    vkDestroyDevice(device, nullptr);
    device = nullptr;
    vkDestroyInstance(vkInstance, nullptr);
    vkInstance = nullptr;
    glfwTerminate();
}

void GlobalRendering::initVulkanInstance()
{
    if (vkInstance != nullptr) {
        Error("Trying to re-init vulkan instance");
    }
    vector<string> instanceExtensionlist;
    getInstanceExtensionSupport(&instanceExtensionlist);
    for (const auto& extensionName : instanceExtensions) {
        if (std::find(instanceExtensionlist.begin(), instanceExtensionlist.end(), extensionName) == instanceExtensionlist.end()) {
            Error("instance extension not supported: " + string(extensionName));
        }
    }
    VkApplicationInfo appInfo{};
    appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    appInfo.pApplicationName = "ShadedPathV";
    appInfo.applicationVersion = VK_MAKE_VERSION(1, 0, 0);
    appInfo.pEngineName = "ShadedPathV";
    appInfo.engineVersion = VK_MAKE_VERSION(1, 0, 0);
    appInfo.apiVersion = VK_API_VERSION_1_4;//VP_KHR_ROADMAP_2022_MIN_API_VERSION;//API_VERSION;


    VkInstanceCreateInfo createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    createInfo.pApplicationInfo = &appInfo;
    createInfo.enabledExtensionCount = static_cast<uint32_t>(instanceExtensions.size());
    createInfo.ppEnabledExtensionNames = instanceExtensions.data();
#   if defined(__APPLE__)    
    createInfo.flags = VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR;
#   endif
    vkInstance = VK_NULL_HANDLE;
    if (engine->isVR()) {
        engine->vr.initVulkanEnable2(createInfo);
    }
    else {
        if (vkCreateInstance(&createInfo, nullptr, &vkInstance) != VK_SUCCESS) {
            Error("failed to create instance!");
        }
    }
    // Detect validation layer status
    detectValidationLayer();
}


QueueFamilyIndices GlobalRendering::findQueueFamilies(VkPhysicalDevice device, bool listmode)
{
    QueueFamilyIndices indices;

    uint32_t queueFamilyCount = 0;
    vkGetPhysicalDeviceQueueFamilyProperties2(device, &queueFamilyCount, nullptr);

    std::vector<VkQueueFamilyProperties2> queueFamilies(queueFamilyCount, VkQueueFamilyProperties2{VK_STRUCTURE_TYPE_QUEUE_FAMILY_PROPERTIES_2, nullptr, {}});
    vkGetPhysicalDeviceQueueFamilyProperties2(device, &queueFamilyCount, queueFamilies.data());
    int i = 0;
    for (const auto& queueFamily2 : queueFamilies) {
        const auto& queueFamily = queueFamily2.queueFamilyProperties;

        if (queueFamily.queueFlags & VK_QUEUE_GRAPHICS_BIT) {
            indices.graphicsFamily = i;
            indices.presentFamily = i; // all graohics queues are also presentation queues
            if (listmode) {
                Log("found graphics queue at index " << i << ", max queues: " << queueFamily.queueCount << endl);
            }
        }
        if (queueFamily.queueFlags & VK_QUEUE_TRANSFER_BIT) {
            indices.transferFamily = i;
            if (listmode) {
                Log("found transfer queue at index " << i << ", max queues: " << queueFamily.queueCount << endl);
                //Log("  other queue flags: " << getQueueFlagsString(queueFamily.queueFlags).c_str() << endl);
            }
        }
        if (engine->presentationMode) {
            VkBool32 presentSupport = true; // TODO hack
            //vkGetPhysicalDeviceSurfaceSupportKHR(device, i, surface, &presentSupport);
            if (presentSupport) {
                //indices.presentFamily = i;
            }
        }
        if (!listmode && indices.isComplete(engine->presentationMode)) {
            break;
        }
        i++;
    }
    i = 0;
    // try to find transfer only queue (supposedly better DMA performance)
    for (const auto& queueFamily2 : queueFamilies) {
        const auto& queueFamily = queueFamily2.queueFamilyProperties;
        if (queueFamily.queueFlags & VK_QUEUE_TRANSFER_BIT) {
            auto flags = queueFamily.queueFlags;
            // cancel out irrelevant bits:
            flags &= ~VK_QUEUE_SPARSE_BINDING_BIT;
            flags &= ~VK_QUEUE_OPTICAL_FLOW_BIT_NV;
            flags &= ~VK_QUEUE_PROTECTED_BIT;
#           if defined(ALLOW_USING_NON_TRANSFER_ONLY_QUEUE)
            if (flags & VK_QUEUE_TRANSFER_BIT && i != indices.graphicsFamily && i != indices.presentFamily) {
                indices.transferFamily = i;
                if (listmode) {
                    Log("ALLOW_USING_NON_TRANSFER_ONLY_QUEUE found transfer queue at index " << i << ", max queues: " << queueFamily.queueCount << endl);
                    //Log("  other queue flags: " << getQueueFlagsString(queueFamily.queueFlags).c_str() << endl);
                }
                break;
            }
#           endif
            if (flags == VK_QUEUE_TRANSFER_BIT) {
                indices.transferFamily = i;
                if (listmode) {
                    Log("found transfer ONLY queue at index " << i << ", max queues: " << queueFamily.queueCount << endl);
                    //Log("  other queue flags: " << getQueueFlagsString(queueFamily.queueFlags).c_str() << endl);
                }
                break;
            }
        }
        i++;
    }
    if (indices.graphicsFamily == indices.transferFamily) {
#       if !defined(ALLOW_USING_NON_TRANSFER_ONLY_QUEUE)
            Error("ERROR: did not find fransfer only queue");
#       else
            Log("WARNING: did not find fransfer only queue" << endl);
#       endif
    }
    return indices;
}

string GlobalRendering::getQueueFlagsString(VkQueueFlags flags)
{
    string t;
    if (flags & VK_QUEUE_GRAPHICS_BIT) t += "GRAPHICS ";
    if (flags & VK_QUEUE_COMPUTE_BIT) t += "COMPUTE ";
    if (flags & VK_QUEUE_TRANSFER_BIT) t += "TRANSFER ";
    if (flags & VK_QUEUE_SPARSE_BINDING_BIT) t += "SPARSE_BINDING ";
    if (flags & VK_QUEUE_PROTECTED_BIT) t += "PROTECTED ";
    if (flags & 0x00000020) t += "VIDEO_DECODE "; // VK_QUEUE_VIDEO_DECODE_BIT_KHR
    if (flags & 0x00000040) t += "VIDEO_ENCODE "; // VK_QUEUE_VIDEO_ENCODE_BIT_KHR 
    if (flags & VK_QUEUE_OPTICAL_FLOW_BIT_NV) t += "OPTICAL_FLOW ";
    return t;
}

uint32_t GlobalRendering::findMemoryTypeIndex(uint32_t typeBits, VkMemoryPropertyFlags properties) {
    VkPhysicalDeviceMemoryProperties2 deviceMemoryProperties{};
    deviceMemoryProperties.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_PROPERTIES_2;
    vkGetPhysicalDeviceMemoryProperties2(physicalDevice, &deviceMemoryProperties);
    for (uint32_t i = 0; i < deviceMemoryProperties.memoryProperties.memoryTypeCount; i++) {
        if ((typeBits & 1) == 1) {
            if ((deviceMemoryProperties.memoryProperties.memoryTypes[i].propertyFlags & properties) == properties) {
                return i;
            }
        }
        typeBits >>= 1;
    }
    return 0;
}


void GlobalRendering::chainNextDeviceFeature(void* elder, void* child)
{
    // cast so we can use pNext pointer:
    VkBaseOutStructure* pElder = (VkBaseOutStructure*)elder;
    VkBaseOutStructure* pChild = (VkBaseOutStructure*)child;
    while (pElder->pNext != nullptr) {
        pElder = pElder->pNext;
    }
    pElder->pNext = pChild;
}

void GlobalRendering::createLogicalDevice()
{
    std::vector<VkDeviceQueueCreateInfo> queueCreateInfos;
    std::set<uint32_t> uniqueQueueFamilies = { familyIndices.graphicsFamily.value() };
    uniqueQueueFamilies.insert({ familyIndices.transferFamily.value() });
    if (engine->presentationMode) {
        uniqueQueueFamilies.insert({ familyIndices.presentFamily.value() });
    }

    float queuePriority[] = {1.0f, 0.9f, 0.9f, 0.9f, 0.9f, 0.9f, 0.9f, 0.9f, 0.9f, 0.9f, 0.9f, 0.9f, 0.9f, 0.9f, 0.9f, 0.9f, 0.9f};
    //float queuePriority[] {1.0f};
    for (uint32_t queueFamily : uniqueQueueFamilies) {
        VkDeviceQueueCreateInfo queueCreateInfo{};
        queueCreateInfo.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
        queueCreateInfo.queueFamilyIndex = queueFamily;
        queueCreateInfo.queueCount = 1;
        queueCreateInfo.pQueuePriorities = &queuePriority[0];
        queueCreateInfos.push_back(queueCreateInfo);
    }

    VkPhysicalDeviceFeatures deviceFeatures{
        // provoke validation layer warning by commenting out following line:
        // https://registry.khronos.org/vulkan/specs/latest/man/html/VkPhysicalDeviceFeatures.html
        .geometryShader = VK_TRUE,
        .samplerAnisotropy = VK_TRUE,
        .textureCompressionBC = VK_TRUE,
        .vertexPipelineStoresAndAtomics = VK_TRUE,
        .fragmentStoresAndAtomics = VK_TRUE,
        .shaderSampledImageArrayDynamicIndexing = VK_TRUE,
        .shaderInt64 = VK_TRUE,
        //deviceFeatures.textureCompressionETC2 = VK_TRUE; not supported on Quadro P2000 with Max-Q Design 1.3.194
        //deviceFeatures.textureCompressionASTC_LDR = VK_TRUE; not supported on Quadro P2000 with Max-Q Design 1.3.194
        //deviceFeatures.dynamicRendering
    };

    // set extension details for mesh shader
    VkPhysicalDeviceMeshShaderFeaturesEXT meshFeatures = {};
    meshFeatures.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MESH_SHADER_FEATURES_EXT;
    meshFeatures.meshShader = VK_TRUE;
    meshFeatures.taskShader = VK_TRUE;

    VkPhysicalDevicePortabilitySubsetFeaturesKHR portability{
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PORTABILITY_SUBSET_FEATURES_KHR,
        .events = VK_TRUE,
    };

    VkPhysicalDeviceVulkan12Features deviceFeatures12{
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES,
#       if defined(__APPLE__)
        .pNext = (void*)&portability,
#       endif
        .storageBuffer8BitAccess = VK_TRUE,
        .uniformAndStorageBuffer8BitAccess = VK_TRUE,
        .shaderSampledImageArrayNonUniformIndexing = VK_TRUE,
        .descriptorBindingSampledImageUpdateAfterBind = VK_TRUE,
        .descriptorBindingStorageImageUpdateAfterBind = VK_TRUE,
        .descriptorBindingUpdateUnusedWhilePending = VK_TRUE,
        .descriptorBindingPartiallyBound = VK_TRUE,
        .descriptorBindingVariableDescriptorCount = VK_TRUE,
        .runtimeDescriptorArray = VK_TRUE,
        .scalarBlockLayout = VK_TRUE,
        .timelineSemaphore = VK_TRUE,
        .bufferDeviceAddress = VK_TRUE,
        .vulkanMemoryModel = VK_TRUE,
        .vulkanMemoryModelDeviceScope = VK_TRUE,
    };

    VkPhysicalDeviceVulkan13Features deviceFeatures13{
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES,
        .shaderDemoteToHelperInvocation = VK_TRUE, // allow to use discard in frag shader
        .synchronization2 = VK_TRUE,
        .maintenance4 = VK_TRUE,
    };
    VkPhysicalDeviceDescriptorIndexingFeatures descriptorIndexingFeatures{};
    descriptorIndexingFeatures.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DESCRIPTOR_INDEXING_FEATURES;
    descriptorIndexingFeatures.descriptorBindingSampledImageUpdateAfterBind = VK_TRUE;

    VkPhysicalDeviceFeatures2 deviceFeatures2{
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,
        .features = deviceFeatures,
    };

    VkPhysicalDeviceSynchronization2FeaturesKHR synchronization2Features{};
    synchronization2Features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SYNCHRONIZATION_2_FEATURES_KHR;
    synchronization2Features.synchronization2 = VK_TRUE;

    // disable geom shaders for mac as they don't support them TODO remove geom shaders alltogether
    // and use compute shaders instead
#   if defined(__APPLE__)
    deviceFeatures2.features.geometryShader = false;
    // use this  in shell: export MVK_CONFIG_USE_METAL_ARGUMENT_BUFFERS=1
    //setenv("MVK_CONFIG_USE_METAL_ARGUMENT_BUFFERS", "1", 1);
    //MVKConfiguration conf;
    //size_t sz;
    //if (vkGetMoltenVKConfigurationMVK(VK_NULL_HANDLE, &conf, &sz) != VK_SUCCESS) Error("cannot call MoltenVK configuration");
    //Log("MoltenVK useMetalArgumentBuffers: " << conf.useMetalArgumentBuffers << endl);
    //vkSetMoltenVKConfigurationMVK();
#   endif
    VkDeviceCreateInfo createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    chainNextDeviceFeature(&createInfo, &deviceFeatures2);
    chainNextDeviceFeature(&createInfo, &deviceFeatures12);
    chainNextDeviceFeature(&createInfo, &deviceFeatures13);
    if (isMeshShading()) {
        chainNextDeviceFeature(&createInfo, &meshFeatures);
        //chainNextDeviceFeature(&createInfo, &deviceAddressFeatures); already done in deviceFeatures12
    }
    if (isSynchronization2()) {
        chainNextDeviceFeature(&createInfo, &synchronization2Features);
    }
    // get rid of validation warning about VkPhysicalDevice16BitStorageFeatures / storageBuffer16BitAccess
    VkPhysicalDevice16BitStorageFeatures storage16BitFeatures{
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_16BIT_STORAGE_FEATURES,
        .storageBuffer16BitAccess = VK_TRUE,
    };
    chainNextDeviceFeature(&createInfo, &storage16BitFeatures);

#   if defined(__APPLE__)
    chainNextDeviceFeature(&createInfo, &portability);
#   endif

    //createInfo.pEnabledFeatures = &deviceFeatures;
    createInfo.queueCreateInfoCount = static_cast<uint32_t>(queueCreateInfos.size());
    createInfo.pQueueCreateInfos = queueCreateInfos.data();
    createInfo.enabledExtensionCount = 0;
    if (engine->presentationMode) {
        createInfo.enabledExtensionCount = static_cast<uint32_t>(deviceExtensions.size());
        createInfo.ppEnabledExtensionNames = deviceExtensions.data();
    }
    createInfo.enabledLayerCount = 0; // no longer used - validation layers handled in kvInstance
    if (engine->isVR()) {
        engine->vr.initVulkanCreateDevice(createInfo);
    }
    else {
        VkResult res = vkCreateDevice(physicalDevice, &createInfo, nullptr, &device);
        if (res != VK_SUCCESS) {
            if (DEBUG_UTILS_EXTENSION) {
                Error("Enabled VK_EXT_DEBUG_UTILS needs Vulkan Configurator running. Did you start it ? ");
            }
            Error("Device Creation failed.");
        }
    }

    vkGetDeviceQueue(device, familyIndices.graphicsFamily.value(), 0, &graphicsQueue);
    engine->util.debugNameObject((uint64_t)graphicsQueue, VK_OBJECT_TYPE_QUEUE, "MAIN GRAPHICS QUEUE");
    vkGetDeviceQueue(device, familyIndices.transferFamily.value(), 0, &transferQueue);
    engine->util.debugNameObject((uint64_t)transferQueue, VK_OBJECT_TYPE_QUEUE, "TRANSFER QUEUE");
    // we normally rely on 2 different queues for multithreading (mainly global updates and render threads)
    // enable single queue rendering with a warning
    if (graphicsQueue == transferQueue) {
        engine->setSingleQueueMode();
        Log("WARNING: Your device does only offer a single queue. Expect severe performance penalties\n");
    }
    if (true) {
        engine->presentation.createPresentQueue(familyIndices.presentFamily.value());
    }
    if (engine->isVR()) {
        engine->vr.create();
    }
}

SwapChainSupportDetails GlobalRendering::querySwapChainSupport(VkPhysicalDevice device) {
    SwapChainSupportDetails details{};
    if (!engine->presentationMode) return details;

    vkGetPhysicalDeviceSurfaceCapabilitiesKHR(device, surface, &details.capabilities);
    uint32_t formatCount;
    vkGetPhysicalDeviceSurfaceFormatsKHR(device, surface, &formatCount, nullptr);

    if (formatCount != 0) {
        details.formats.resize(formatCount);
        vkGetPhysicalDeviceSurfaceFormatsKHR(device, surface, &formatCount, details.formats.data());
    }
    uint32_t presentModeCount;
    vkGetPhysicalDeviceSurfacePresentModesKHR(device, surface, &presentModeCount, nullptr);

    if (presentModeCount != 0) {
        details.presentModes.resize(presentModeCount);
        vkGetPhysicalDeviceSurfacePresentModesKHR(device, surface, &presentModeCount, details.presentModes.data());
    }
    return details;
}

void GlobalRendering::createCommandPool(VkCommandPool& pool, std::string name)
{
    VkCommandPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.queueFamilyIndex = familyIndices.graphicsFamily.value();
    poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    if (vkCreateCommandPool(device, &poolInfo, nullptr, &pool) != VK_SUCCESS) {
        Error("failed to create command pool!");
    }
    if (!name.empty()) {
        engine->util.debugNameObjectCommandPool(pool, name.c_str());
    }
}

void GlobalRendering::createCommandPoolTransfer(VkCommandPool& pool)
{
    VkCommandPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.queueFamilyIndex = familyIndices.transferFamily.value();
    poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    if (vkCreateCommandPool(device, &poolInfo, nullptr, &pool) != VK_SUCCESS) {
        Error("failed to create transfer command pool!");
    }
}

void GlobalRendering::createCommandPools()
{
    createCommandPool(commandPool);
    createCommandPoolTransfer(commandPoolTransfer);
    workerThreadResources.resize(engine->numWorkerThreads); // Initialize the vector with the appropriate size
    for (int i = 0; i < engine->numWorkerThreads; i++) {
        //workerThreadResources[i].threadResourcesIndex = i;
        createCommandPool(workerThreadResources[i].commandPool, engine->util.createDebugName("WorkerThreadCommandPool_", i));
    }
}

VkCommandBuffer GlobalRendering::beginSingleTimeCommandsIdle(QueueSelector queue) {
    engine->fir();
    //Log("beginSingleTimeCommands. Copy Buffers?\n");
    VkCommandBufferAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    if (queue == QueueSelector::GRAPHICS) {
        allocInfo.commandPool = commandPool;
    } else if (queue == QueueSelector::TRANSFER) {
        allocInfo.commandPool = commandPoolTransfer;
    }
    allocInfo.commandBufferCount = 1;
    VkCommandBuffer commandBuffer;
    vkAllocateCommandBuffers(device, &allocInfo, &commandBuffer);
    VkCommandBufferBeginInfo beginInfo{};
    engine->util.debugNameObjectCommandBuffer(commandBuffer, "SINGLE TIME COMMAND BUFFER");
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(commandBuffer, &beginInfo);
    return commandBuffer;
}

void GlobalRendering::endSingleTimeCommandsIdle(VkCommandBuffer commandBuffer, QueueSelector queue, uint64_t flags) {
    engine->fir();
    vkEndCommandBuffer(commandBuffer);
    VkSubmitInfo submitInfo{};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &commandBuffer;
    if (flags & QUEUE_FLAG_PERMANENT_UPDATE) {
        Log("submit single command via graphics queue")
    } else if (queue == QueueSelector::GRAPHICS) {
        vkQueueSubmit(graphicsQueue, 1, &submitInfo, VK_NULL_HANDLE);
        vkQueueWaitIdle(graphicsQueue);
        vkFreeCommandBuffers(device, commandPool, 1, &commandBuffer);
    } else if (queue == QueueSelector::TRANSFER) {
        //Log("submit via transfer queue\n");
        vkQueueSubmit(transferQueue, 1, &submitInfo, VK_NULL_HANDLE);
        //Log("submit via transfer queue END\n");
        vkQueueWaitIdle(transferQueue);
        vkFreeCommandBuffers(device, commandPoolTransfer, 1, &commandBuffer);
    }
}

void GlobalRendering::createBuffer(VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags properties, VkBuffer& buffer, VkDeviceMemory& bufferMemory, string bufferDebugName) {
    VkBufferCreateInfo bufferInfo{};
    bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bufferInfo.size = size;
    bufferInfo.usage = usage;
    bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    if (vkCreateBuffer(device, &bufferInfo, nullptr, &buffer) != VK_SUCCESS) {
        Error("failed to create buffer!");
    }
    //Log("createBuffer: " << hex << buffer << endl);

    VkMemoryRequirements memRequirements;
    vkGetBufferMemoryRequirements(device, buffer, &memRequirements);

    VkMemoryAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memRequirements.size;
    allocInfo.memoryTypeIndex = findMemoryTypeIndex(memRequirements.memoryTypeBits, properties);
    VkMemoryAllocateFlagsInfo allocFlagsInfo{};
    allocFlagsInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO;
    allocFlagsInfo.flags = VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT;
    if (properties & VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT) {
        allocInfo.pNext = &allocFlagsInfo;
    }

    auto ret = vkAllocateMemory(device, &allocInfo, nullptr, &bufferMemory);
    if ( ret != VK_SUCCESS) {
        Error("failed to allocate buffer memory!");
    }

    vkBindBufferMemory(device, buffer, bufferMemory, 0);
    engine->util.debugNameObjectBuffer(buffer, bufferDebugName.c_str());
    string memName = bufferDebugName + " memory";
    engine->util.debugNameObjectDeviceMemory(bufferMemory, memName.c_str());
}

void GlobalRendering::copyBuffer(VkBuffer srcBuffer, VkBuffer dstBuffer, VkDeviceSize size, uint64_t pos, QueueSelector queue, uint64_t flags) {
    auto commandBuffer = beginSingleTimeCommandsIdle(queue);
    VkBufferCopy copyRegion{};
    copyRegion.srcOffset = 0; // Optional
    copyRegion.dstOffset = pos; // Optional
    copyRegion.size = size;
    vkCmdCopyBuffer(commandBuffer, srcBuffer, dstBuffer, 1, &copyRegion);
    endSingleTimeCommandsIdle(commandBuffer, queue);
}

VkDeviceSize GlobalRendering::minAlign(VkDeviceSize size, VkDeviceSize alignment)
{
    if (alignment == 0) {
        return size; // no alignment needed
    }
    if (size % alignment == 0) {
        return size; // already aligned
    }
    return ((size + alignment - 1) / alignment) * alignment; // round up to next multiple of alignment
}

void GlobalRendering::uploadBuffer(VkBufferUsageFlagBits usage, VkDeviceSize bufferSize, const void* src, VkBuffer& buffer, VkDeviceMemory& bufferMemory,
    string bufferDebugName, QueueSelector queue, uint64_t flags)
{
    if (bufferSize % 4 != 0) {
        Error("Buffer size must be a multiple of 4 bytes. You may want to use GlobalRendering::minAlign() to get corrected size.");
    }
    VkBuffer stagingBuffer;
    VkDeviceMemory stagingBufferMemory;
    createBuffer(bufferSize, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
        stagingBuffer, stagingBufferMemory, bufferDebugName + " Staging");

    void* data;
    vkMapMemory(engine->globalRendering.device, stagingBufferMemory, 0, bufferSize, 0, &data);
    memcpy(data, src, (size_t)bufferSize);
    vkUnmapMemory(engine->globalRendering.device, stagingBufferMemory);

    createBuffer(bufferSize, VK_BUFFER_USAGE_TRANSFER_DST_BIT | usage, VK_MEMORY_HEAP_DEVICE_LOCAL_BIT,
        buffer, bufferMemory, bufferDebugName);

    //for (int i = 0; i < 10000; i++)
    engine->globalRendering.copyBuffer(stagingBuffer, buffer, bufferSize, 0, queue);

    vkDestroyBuffer(engine->globalRendering.device, stagingBuffer, nullptr);
    vkFreeMemory(engine->globalRendering.device, stagingBufferMemory, nullptr);
    //vkDestroyBuffer(engine->global.device, buffer, nullptr);
    //vkFreeMemory(engine->global.device, bufferMemory, nullptr);
}

uint64_t GlobalRendering::reserveInGlobalBuffer(VkDeviceSize bufferSize, GPUMemoryChunk* chunk)
{
    auto pos = allocateMeshStorage(bufferSize, chunk);
    return pos;
}

uint64_t GlobalRendering::copyToGlobalBuffer(VkDeviceSize bufferSize, const void* src, GPUMemoryChunk* chunk, uint64_t offset, QueueSelector queue)
{
    VkBuffer stagingBuffer;
    VkDeviceMemory stagingBufferMemory;
    createBuffer(bufferSize, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
        stagingBuffer, stagingBufferMemory, "Staging");

    void* data;
    vkMapMemory(engine->globalRendering.device, stagingBufferMemory, 0, bufferSize, 0, &data);
    memcpy(data, src, (size_t)bufferSize);
    vkUnmapMemory(engine->globalRendering.device, stagingBufferMemory);

    engine->globalRendering.copyBuffer(stagingBuffer, chunk->buffer, bufferSize, offset, queue);

    vkDestroyBuffer(engine->globalRendering.device, stagingBuffer, nullptr);
    vkFreeMemory(engine->globalRendering.device, stagingBufferMemory, nullptr);
    return offset;
}

uint64_t GlobalRendering::uploadToGlobalBuffer(VkDeviceSize bufferSize, const void* src, GPUMemoryChunk* chunk, QueueSelector queue)
{
    Error("Deleted");
    if (bufferSize % 4 != 0) {
        Error("Buffer size must be a multiple of 4 bytes. You may want to use GlobalRendering::minAlign() to get corrected size.");
    }
    auto pos = allocateMeshStorage(bufferSize, chunk);
    copyToGlobalBuffer(bufferSize, src, chunk, pos, queue);
    return pos;
}

void GlobalRendering::createTextureSampler()
{
    VkSamplerCreateInfo samplerInfo{};
    samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    samplerInfo.magFilter = VK_FILTER_LINEAR;
    samplerInfo.minFilter = VK_FILTER_LINEAR;
    samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerInfo.anisotropyEnable = VK_TRUE;
    samplerInfo.maxAnisotropy = globalDeviceInfo.properties.limits.maxSamplerAnisotropy;
    samplerInfo.borderColor = VK_BORDER_COLOR_INT_OPAQUE_BLACK;
    samplerInfo.unnormalizedCoordinates = VK_FALSE;
    samplerInfo.compareEnable = VK_FALSE;
    samplerInfo.compareOp = VK_COMPARE_OP_ALWAYS;
    samplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    samplerInfo.mipLodBias = 0.0f;
    // float values mean mip level: 0.0 is most detailed e.g. 10.0 is single pixel if there are 11 mip levels
    samplerInfo.minLod = 0.0f;
    samplerInfo.maxLod = VK_LOD_CLAMP_NONE;
    //samplerInfo.minLod = 6.0f;
    //samplerInfo.maxLod = 6.0f;
    textureSampler_TEXTURE_TYPE_MIPMAP_IMAGE = samplerCache.getOrCreateSampler(device, samplerInfo);
    // test gltf sampler:
    //samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    //samplerInfo.magFilter = VK_FILTER_NEAREST;
    //samplerInfo.minFilter = VK_FILTER_NEAREST;
    //samplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    //samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    //samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    //samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    //samplerInfo.mipLodBias = 0.0f;
    //samplerInfo.anisotropyEnable = VK_FALSE;
    //samplerInfo.maxAnisotropy = 1;
    //samplerInfo.compareEnable = VK_FALSE;
    //samplerInfo.compareOp = VK_COMPARE_OP_ALWAYS;
    //samplerInfo.minLod = 0.0f;
    //samplerInfo.maxLod = VK_LOD_CLAMP_NONE;
    //samplerInfo.borderColor = VK_BORDER_COLOR_INT_OPAQUE_BLACK;
    //samplerInfo.unnormalizedCoordinates = VK_FALSE;
    // float values mean mip level: 0.0 is most detailed e.g. 10.0 is single pixel if there are 11 mip levels


    //if (vkCreateSampler(device, &samplerInfo, nullptr, &textureSampler[(int)TextureType::TEXTURE_TYPE_MIPMAP_IMAGE]) != VK_SUCCESS) {
    //    Error("failed to create texture sampler TEXTURE_TYPE_MIPMAP_IMAGE!");
    //}

    // change for heightmaps:
    samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE; // makes border color irrelevant
    samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerInfo.maxLod = 0.0f;
    samplerInfo.anisotropyEnable = VK_FALSE;
    samplerInfo.magFilter = VK_FILTER_NEAREST; // this: do not interpolate heightmap values
    samplerInfo.minFilter = VK_FILTER_NEAREST;

    textureSampler_TEXTURE_TYPE_HEIGHT = samplerCache.getOrCreateSampler(device, samplerInfo);

    //if (vkCreateSampler(device, &samplerInfo, nullptr, &textureSampler[(int)TextureType::TEXTURE_TYPE_HEIGHT]) != VK_SUCCESS) {
    //    Error("failed to create texture sampler TEXTURE_TYPE_HEIGHT!");
    //}
}

VkImageView GlobalRendering::createImageView(VkImage image, VkFormat format, VkImageAspectFlags aspectFlags, uint32_t mipLevels) {
    VkImageViewCreateInfo viewInfo{};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = image;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = format;
    viewInfo.subresourceRange.aspectMask = aspectFlags;
    viewInfo.subresourceRange.baseMipLevel = 0;
    viewInfo.subresourceRange.levelCount = mipLevels;
    viewInfo.subresourceRange.baseArrayLayer = 0;
    viewInfo.subresourceRange.layerCount = 1;

    VkImageView imageView;
    if (vkCreateImageView(device, &viewInfo, nullptr, &imageView) != VK_SUCCESS) {
        Error("failed to create texture image view!");
    }

    return imageView;
}

VkImageView GlobalRendering::createImageViewCube(VkImage image, VkFormat format, VkImageAspectFlags aspectFlags, uint32_t mipLevels) {
    VkImageViewCreateInfo viewInfo{};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = image;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_CUBE;
    viewInfo.format = format;
    viewInfo.subresourceRange.aspectMask = aspectFlags;
    viewInfo.subresourceRange.baseMipLevel = 0;
    viewInfo.subresourceRange.levelCount = mipLevels;
    viewInfo.subresourceRange.baseArrayLayer = 0;
    viewInfo.subresourceRange.layerCount = 6;

    VkImageView imageView;
    if (vkCreateImageView(device, &viewInfo, nullptr, &imageView) != VK_SUCCESS) {
        Error("failed to create texture image view!");
    }

    return imageView;
}

void GlobalRendering::createImage(uint32_t width, uint32_t height, uint32_t mipLevels, VkSampleCountFlagBits numSamples, VkFormat format, VkImageTiling tiling, VkImageUsageFlags usage,
                                  VkMemoryPropertyFlags properties, VkImage& image, VkDeviceMemory& imageMemory, const char* debugName, uint32_t layers) {
    VkImageCreateInfo imageInfo{};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.extent.width = width;
    imageInfo.extent.height = height;
    imageInfo.extent.depth = 1;
    imageInfo.mipLevels = mipLevels;
    imageInfo.arrayLayers = layers;
    imageInfo.format = format;
    imageInfo.tiling = tiling;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    imageInfo.usage = usage;
    imageInfo.samples = numSamples;
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (layers == 6) {
        imageInfo.flags = VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT;
    }
    else {
        imageInfo.imageType = VK_IMAGE_TYPE_2D;
    }

    if (vkCreateImage(device, &imageInfo, nullptr, &image) != VK_SUCCESS) {
        Error("failed to create image!");
    }
    engine->util.debugNameObjectImage(image, debugName);

    VkMemoryRequirements memRequirements;
    vkGetImageMemoryRequirements(device, image, &memRequirements);

    VkMemoryAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memRequirements.size;
    allocInfo.memoryTypeIndex = engine->globalRendering.findMemoryTypeIndex(memRequirements.memoryTypeBits, properties);

    if (vkAllocateMemory(device, &allocInfo, nullptr, &imageMemory) != VK_SUCCESS) {
        Error("failed to allocate image memory!");
    }

    vkBindImageMemory(device, image, imageMemory, 0);
    string memName = debugName;
    memName += "_dev_mem";
    engine->util.debugNameObjectDeviceMemory(imageMemory, memName.c_str());
}

void GlobalRendering::createCubeMapFrom2dTexture(string textureName2d, string textureNameCube)
{
    FrameBufferAttachment attachment{};
    TextureInfo* twoD = engine->textureStore.getTexture(textureName2d);

    createImageCube(twoD->vulkanTexture.width, twoD->vulkanTexture.height, twoD->vulkanTexture.levelCount, VK_SAMPLE_COUNT_1_BIT, twoD->vulkanTexture.imageFormat, VK_IMAGE_TILING_OPTIMAL,
        VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
        attachment.image, attachment.memory, textureNameCube.c_str());
    auto cmd = beginSingleTimeCommandsIdle();

    auto subresourceRangeSrc = VkImageSubresourceRange{ VK_IMAGE_ASPECT_COLOR_BIT, 0, twoD->vulkanTexture.levelCount, 0, 1 };
    auto subresourceRangeDest = VkImageSubresourceRange{ VK_IMAGE_ASPECT_COLOR_BIT, 0, twoD->vulkanTexture.levelCount, 0, 6 };

    // Transition destination image to transfer destination layout
    VkImageMemoryBarrier dstBarrier{};
    dstBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    dstBarrier.srcAccessMask = 0;
    dstBarrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    dstBarrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    dstBarrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    dstBarrier.image = attachment.image;
    dstBarrier.subresourceRange = subresourceRangeDest;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
        0, 0, nullptr, 0, nullptr, 1, &dstBarrier);

    // Transition source image from LAYOUT_SHADER_READ_ONLY_OPTIMAL to transfer destination layout
    VkImageMemoryBarrier srcBarrier{};
    srcBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    srcBarrier.srcAccessMask = 0;
    srcBarrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    srcBarrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    srcBarrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    srcBarrier.image = twoD->vulkanTexture.image;
    srcBarrier.subresourceRange = subresourceRangeSrc;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
        0, 0, nullptr, 0, nullptr, 1, &srcBarrier);

    VkImageCopy imageCopyRegion{};
    imageCopyRegion.srcSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    imageCopyRegion.srcSubresource.layerCount = 1;
    imageCopyRegion.dstSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    imageCopyRegion.dstSubresource.layerCount = 1;
    imageCopyRegion.extent.depth = 1;

    // copy all layers
    for (uint32_t layer = 0; layer < 6; layer++) {
        imageCopyRegion.dstSubresource.baseArrayLayer = layer;
        // copy all mips:
        for (uint32_t mip = 0; mip < twoD->vulkanTexture.levelCount; mip++) {
            imageCopyRegion.srcSubresource.mipLevel = mip;
            imageCopyRegion.dstSubresource.mipLevel = mip;
            imageCopyRegion.extent.width = twoD->vulkanTexture.width >> mip;
            imageCopyRegion.extent.height = twoD->vulkanTexture.height >> mip;
            vkCmdCopyImage(
                cmd,
                twoD->vulkanTexture.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                attachment.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                1,
                &imageCopyRegion);

        }
    }
    // Transition destination image to LAYOUT_SHADER_READ_ONLY_OPTIMAL
    dstBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    dstBarrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    dstBarrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    dstBarrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    dstBarrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    dstBarrier.image = attachment.image;
    dstBarrier.subresourceRange = subresourceRangeDest;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
        0, 0, nullptr, 0, nullptr, 1, &dstBarrier);

    // Transition source image back to LAYOUT_SHADER_READ_ONLY_OPTIMAL
    srcBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    srcBarrier.srcAccessMask = 0;
    srcBarrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    srcBarrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    srcBarrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    srcBarrier.image = twoD->vulkanTexture.image;
    srcBarrier.subresourceRange = subresourceRangeSrc;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
        0, 0, nullptr, 0, nullptr, 1, &srcBarrier);

    endSingleTimeCommandsIdle(cmd);

    ::TextureInfo* texture = engine->textureStore.createTextureSlot(textureNameCube);
    // after creating a texture slot we HAVE TO reload texture pointers as they might have been moved to make room...
    twoD = engine->textureStore.getTexture(textureName2d);

    // copy base ktx texture fields and the adapt for new cube map:
    texture->vulkanTexture = twoD->vulkanTexture;
    texture->vulkanTexture.deviceMemory = nullptr;
    texture->vulkanTexture.layerCount = 6;
    texture->vulkanTexture.imageFormat = twoD->vulkanTexture.imageFormat;
    texture->vulkanTexture.image = attachment.image;
    texture->vulkanTexture.viewType = VK_IMAGE_VIEW_TYPE_CUBE;
    texture->vulkanTexture.deviceMemory = attachment.memory;
    texture->vulkanTexture.levelCount = twoD->vulkanTexture.levelCount;
    texture->isKtxCreated = false;
    texture->imageView = createImageViewCube(texture->vulkanTexture.image, texture->vulkanTexture.imageFormat, VK_IMAGE_ASPECT_COLOR_BIT, texture->vulkanTexture.levelCount);
    texture->hash = twoD->hash + 1; // probably not needed, but we don't want the hash to be the same a s for the 2d texture, so we just add 1 to it
    engine->textureStore.setTextureActive(textureNameCube, true);
    //texture->available = true;
}

void GlobalRendering::destroyImage(VkImage image, VkDeviceMemory imageMemory)
{
    vkDestroyImage(device, image, nullptr);
    vkFreeMemory(device, imageMemory, nullptr);
}

void GlobalRendering::destroyImageView(VkImageView imageView)
{
    vkDestroyImageView(device, imageView, nullptr);
}

void GlobalRendering::createViewportState(ShaderState& shaderState) {
    VkViewport viewport{};
    viewport.x = 0.0f;
    viewport.y = 0.0f;
    viewport.width = (float)engine->getBackBufferExtent().width;
    viewport.height = (float)engine->getBackBufferExtent().height;
    viewport.minDepth = 0.0f;
    viewport.maxDepth = 1.0f;

    VkRect2D scissor{};
    scissor.offset = { 0, 0 };
    scissor.extent = engine->getBackBufferExtent();

    VkPipelineViewportStateCreateInfo viewportState{};
    viewportState.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    viewportState.viewportCount = 1;
    viewportState.pViewports = &shaderState.viewport;
    viewportState.scissorCount = 1;
    viewportState.pScissors = &shaderState.scissor;

    shaderState.viewport = viewport;
    shaderState.scissor = scissor;
    shaderState.viewportState = viewportState;
}

void GlobalRendering::logDeviceLimits()
{
    Log("maxUniformBufferRange (width of one buffer) " << globalDeviceInfo.properties.limits.maxUniformBufferRange << endl);
    Log("minMemoryMapAlignment " << globalDeviceInfo.properties.limits.minMemoryMapAlignment << endl);
    Log("minUniformBufferOffsetAlignment " << globalDeviceInfo.properties.limits.minUniformBufferOffsetAlignment << endl);
    Log("maxDescriptorSetSampledImages " << globalDeviceInfo.properties.limits.maxDescriptorSetSampledImages << endl);
    Log("maxPushConstantsSize " << globalDeviceInfo.properties.limits.maxPushConstantsSize << endl);
    Log("maxMemoryAllocationCount: " << globalDeviceInfo.properties.limits.maxMemoryAllocationCount << endl);
    Log("maxStorageBufferRange: " << globalDeviceInfo.properties.limits.maxStorageBufferRange << endl);
    // maxDescriptorSetSampledImages
}

GPUImage* GlobalRendering::createImage(vector<GPUImage>& list, const char *debugName, uint32_t width, uint32_t height)
{
    GPUImage gpui;
    if (width <= 0 || height <= 0) {
        width = engine->getBackBufferExtent().width;
        height = engine->getBackBufferExtent().height;
    }
    gpui.width = width;
    gpui.height = height;
    gpui.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    gpui.layout = VK_IMAGE_LAYOUT_UNDEFINED;
    gpui.rendered = false;
    gpui.consumed = false;
    createImage(gpui.width, gpui.height, 1, VK_SAMPLE_COUNT_1_BIT, ImageFormat, VK_IMAGE_TILING_OPTIMAL,
        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, gpui.fba.image, gpui.fba.memory, debugName);
    gpui.fba.view = createImageView(gpui.fba.image, ImageFormat, VK_IMAGE_ASPECT_COLOR_BIT, 1);
    list.push_back(gpui);
    return &list.back();
}

void GlobalRendering::createDumpImage(GPUImage& gpui, uint32_t width, uint32_t height)
{
    assert(gpui.fba.image == nullptr);
    if (width <= 0 || height <= 0) {
        width = engine->getBackBufferExtent().width;
        height = engine->getBackBufferExtent().height;
    }
    gpui.width = width;
    gpui.height = height;
    createImage(gpui.width, gpui.height, 1, VK_SAMPLE_COUNT_1_BIT, ImageFormat, VK_IMAGE_TILING_LINEAR,
        VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
        gpui.fba.image, gpui.fba.memory, "dump image");
    // Get layout of the image (including row pitch)
    VkImageSubresource subResource{};
    subResource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;

    vkGetImageSubresourceLayout(device, gpui.fba.image, &subResource, &gpui.subResourceLayout);

    // Map image memory so we can start copying from it
    vkMapMemory(device, gpui.fba.memory, 0, VK_WHOLE_SIZE, 0, (void**)&gpui.imagedata);
    gpui.imagedata += gpui.subResourceLayout.offset;
}

void GlobalRendering::consolidateCommandBuffers(CommandBufferArray& cmdBufs, FrameResources* fr)
{
    assert(fr->numCommandBuffers > 0);
    assert(fr->numCommandBuffers < MAX_COMMAND_BUFFERS_PER_DRAW);
    int index = 0;
    fr->forEachCommandBuffer([&index, &cmdBufs](VkCommandBuffer b) {
        //Log("cmd buffer " << b << endl);
        cmdBufs[index++] = b;
        });
}

void GlobalRendering::makeGPUImage(FrameBufferAttachment* fba, GPUImage& gpui)
{
    gpui.width = engine->getBackBufferExtent().width;
    gpui.height = engine->getBackBufferExtent().height;
    gpui.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    gpui.layout = VK_IMAGE_LAYOUT_UNDEFINED;
    gpui.rendered = true;
    gpui.consumed = false;
    gpui.fba = *fba;
}

void GlobalRendering::dumpToFile(FrameBufferAttachment* fba, DirectImage& di)
{
    GPUImage gpui;
    makeGPUImage(fba, gpui);
    di.dumpToFile(&gpui);
}

void GlobalRendering::present(FrameResources* fr, DirectImage& di, WindowInfo* winfo)
{
    engine->presentation.presentImage(fr, winfo);
}

void GlobalRendering::preFrame(FrameResources* fr)
{
    if (engine->isVR()) {
#if defined(OPENXR_AVAILABLE)
        engine->vr.pollEvent();
        engine->vr.frameWait();
        engine->vr.frameBegin(*fr);
#endif
    }
}

void GlobalRendering::postFrame(FrameResources* fr)
{
}

// submit to graphics queue, called only from queue submit thread
// 1) finalize command buffers
// 2) wait for last frame to be processed (last submit has finished)
// 3) submit new command buffers
// 4) call preocessImage to process last frame
void GlobalRendering::submit(FrameResources* fr)
{
    //Log("submit thread submitting frame " << fr->frameNum << endl);
    consolidateCommandBuffers(submitCommandBuffers, fr);
    VkSubmitInfo submitInfo{};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;

    //VkSemaphore waitSemaphores[] = { tr.imageAvailableSemaphore };
    //VkPipelineStageFlags waitStages[] = { VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT };
    //tr.waitStages[0] = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    submitInfo.waitSemaphoreCount = 0;
    submitInfo.pWaitSemaphores = nullptr;//waitSemaphores;
    //submitInfo.pWaitDstStageMask = &tr.waitStages[0];
    submitInfo.commandBufferCount = static_cast<uint32_t>(fr->numCommandBuffers);
    submitInfo.pCommandBuffers = &submitCommandBuffers[0];
    //VkSemaphore signalSemaphores[] = { tr.renderFinishedSemaphore };
    submitInfo.signalSemaphoreCount = 0;
    submitInfo.pSignalSemaphores = nullptr; // signalSemaphores;
    // wait for last submit to finish:
    vkWaitForFences(device, 1, &queueSubmitFence, VK_TRUE, UINT64_MAX);
    vkResetFences(device, 1, &queueSubmitFence);
    // submit next frame
    VkResult res = vkQueueSubmit(graphicsQueue, 1, &submitInfo, queueSubmitFence);
    if (res != VK_SUCCESS) {
        Log("submit failed " << res << endl);
        Error("failed to submit draw command buffer!");
    }
    //Log("submit fence " << fr->inFlightFence << " index " << fr->frameIndex << endl);
    fr->clearDrawResults();
}

void GlobalRendering::processImage(FrameResources* fr)
{
}

void GlobalRendering::writeCubemapToFile(TextureInfo* cubemap, const std::string& filename) {
    // Ensure the cubemap is valid
    if (!cubemap || !cubemap->vulkanTexture.image) {
        Error("Invalid cubemap texture");
        return;
    }

    // Create a KTX2 texture object
    ktxTextureCreateInfo createInfo = {};
    createInfo.vkFormat = cubemap->vulkanTexture.imageFormat;
    createInfo.baseWidth = cubemap->vulkanTexture.width;
    createInfo.baseHeight = cubemap->vulkanTexture.height;
    createInfo.baseDepth = 1;
    createInfo.numDimensions = 2;
    createInfo.numLevels = cubemap->vulkanTexture.levelCount;
    createInfo.numLayers = 1;
    createInfo.numFaces = 6;
    createInfo.isArray = KTX_FALSE;
    createInfo.generateMipmaps = KTX_FALSE;

    ktxTexture2* kTexture;
    KTX_error_code result = ktxTexture2_Create(&createInfo, KTX_TEXTURE_CREATE_ALLOC_STORAGE, &kTexture);
    if (result != KTX_SUCCESS) {
        Error("Failed to create KTX2 texture");
        return;
    }

    // Create a staging buffer
    uint32_t totalImageSize = 0;
    uint32_t bpp = engine->util.getBytesPerPixel(cubemap->vulkanTexture.imageFormat);
    bool isCompressed = engine->util.isCompressedFormat(cubemap->vulkanTexture.imageFormat);

    for (uint32_t level = 0; level < cubemap->vulkanTexture.levelCount; ++level) {
        uint32_t width = cubemap->vulkanTexture.width >> level; 
        uint32_t height = cubemap->vulkanTexture.height >> level;
        uint32_t mipSize;
        if (isCompressed) {
            uint32_t numBlocksX = (width + 3) / 4;
            uint32_t numBlocksY = (height + 3) / 4;
            mipSize = numBlocksX * numBlocksY * bpp;
        } else {
            mipSize = width * height * bpp;
        }
        totalImageSize += mipSize * 6; // 6 faces
        //Log("mipSize for width " << width << " " << mipSize << " totalImageSize " << totalImageSize << endl);
    }

    VkBuffer stagingBuffer;
    VkDeviceMemory stagingBufferMemory;
    createBuffer(totalImageSize, VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, stagingBuffer, stagingBufferMemory, "Staging Buffer");


    // Change image layout for all cubemap faces to transfer destination
    {
        VkCommandBuffer commandBuffer = beginSingleTimeCommandsIdle();
        VkImageSubresourceRange subresourceRange{};
        subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        subresourceRange.baseMipLevel = 0;
        subresourceRange.levelCount = cubemap->vulkanTexture.levelCount;
        subresourceRange.layerCount = 6;

        //vulkanDevice->beginCommandBuffer(cmdBuf);
        VkImageMemoryBarrier imageMemoryBarrier{};
        imageMemoryBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        imageMemoryBarrier.image = cubemap->vulkanTexture.image;
        imageMemoryBarrier.oldLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        imageMemoryBarrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        imageMemoryBarrier.srcAccessMask = 0;
        imageMemoryBarrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        imageMemoryBarrier.subresourceRange = subresourceRange;
        vkCmdPipelineBarrier(commandBuffer, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &imageMemoryBarrier);
        //vulkanDevice->flushCommandBuffer(cmdBuf, queue, false);
        endSingleTimeCommandsIdle(commandBuffer);
    }

    // Copy data from Vulkan cubemap to staging buffer
    VkCommandBuffer commandBuffer = beginSingleTimeCommandsIdle();
    VkDeviceSize bufferOffset = 0;
    for (uint32_t level = 0; level < cubemap->vulkanTexture.levelCount; ++level) {
        for (uint32_t face = 0; face < 6; ++face) {
            VkImageSubresourceLayers subresourceLayers = {};
            subresourceLayers.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            subresourceLayers.mipLevel = level;
            subresourceLayers.baseArrayLayer = face;
            subresourceLayers.layerCount = 1;

            VkBufferImageCopy region = {};
            region.bufferOffset = bufferOffset;
            region.bufferRowLength = 0;
            region.bufferImageHeight = 0;
            region.imageSubresource = subresourceLayers;
            region.imageOffset = { 0, 0, 0 };
            region.imageExtent = { cubemap->vulkanTexture.width >> level, cubemap->vulkanTexture.height >> level, 1 };

            vkCmdCopyImageToBuffer(commandBuffer, cubemap->vulkanTexture.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, stagingBuffer, 1, &region);
            //Log("vkCmdCopyImageToBuffer offset " << bufferOffset << " extent " << region.imageExtent.width << endl);

            if (isCompressed) {
                uint32_t numBlocksX = (region.imageExtent.width + 3) / 4;
                uint32_t numBlocksY = (region.imageExtent.height + 3) / 4;
                bufferOffset += numBlocksX * numBlocksY * bpp;
            }
            else {
                bufferOffset += region.imageExtent.width * region.imageExtent.height * bpp;
            }
        }
    }

    endSingleTimeCommandsIdle(commandBuffer);

    // Map the staging buffer and copy data to KTX texture
    void* data;
    vkMapMemory(engine->globalRendering.device, stagingBufferMemory, 0, totalImageSize, 0, &data);

    uint32_t offsetSrc = 0;
    for (uint32_t level = 0; level < cubemap->vulkanTexture.levelCount; ++level) {
        for (uint32_t face = 0; face < 6; ++face) {
            ktx_size_t offsetDest;
            ktxTexture_GetImageOffset(ktxTexture(kTexture), level, 0, face, &offsetDest);
            uint32_t mipWidth = cubemap->vulkanTexture.width >> level;
            uint32_t mipHeight = cubemap->vulkanTexture.height >> level;
            VkDeviceSize mipSize;
            if (isCompressed) {
                uint32_t numBlocksX = (mipWidth + 3) / 4;
                uint32_t numBlocksY = (mipHeight + 3) / 4;
                mipSize = numBlocksX * numBlocksY * bpp;
            }
            else {
                mipSize = mipWidth * mipHeight * bpp;
            }
            memcpy(ktxTexture_GetData(ktxTexture(kTexture)) + offsetDest, static_cast<char*>(data) + offsetSrc, mipSize);
            offsetSrc += mipSize;
            //Log("memcpy offset " << offsetSrc << " mipsize " << mipSize << endl);
        }
    }

    vkUnmapMemory(engine->globalRendering.device, stagingBufferMemory);

    // Write the KTX2 texture to a file
    result = ktxTexture_WriteToNamedFile(ktxTexture(kTexture), filename.c_str());
    if (result != KTX_SUCCESS) {
        Error("Failed to write KTX2 texture to file");
    }

    // Clean up
    ktxTexture_Destroy(ktxTexture(kTexture));
    vkDestroyBuffer(engine->globalRendering.device, stagingBuffer, nullptr);
    vkFreeMemory(engine->globalRendering.device, stagingBufferMemory, nullptr);
}

void GlobalRendering::destroyImage(GPUImage* image)
{
    destroyImageView(image->fba.view);
    destroyImage(image->fba.image, image->fba.memory);
}

// Define the static member variable
bool GlobalRendering::validationMessageReceived_General = false;
bool GlobalRendering::validationMessageReceived_LegacyDetection = false;

// Static callback implementation
VKAPI_ATTR VkBool32 VKAPI_CALL GlobalRendering::debugCallback(
    VkDebugUtilsMessageSeverityFlagBitsEXT messageSeverity,
    VkDebugUtilsMessageTypeFlagsEXT messageType,
    const VkDebugUtilsMessengerCallbackDataEXT* pCallbackData,
    void* pUserData)
{
    //if (strcmp(pCallbackData->pMessageIdName, "VALIDATION_TEST") == 0) {
    //    validationMessageReceived_General = true;
    //}
    if (strcmp(pCallbackData->pMessageIdName, "WARNING-legacy-gpdp2") == 0) {
        validationMessageReceived_LegacyDetection = true;
        // we found no good way to check general validation layer presence, but it is safe to say that
        // if this legacy warning is present, then validation layers are active
        validationMessageReceived_General = true;
    }

    return VK_TRUE;
}

void GlobalRendering::detectValidationLayer()
{
    // Step 1: Create debug messenger
    auto vkCreateDebugUtilsMessengerEXT = (PFN_vkCreateDebugUtilsMessengerEXT)
        vkGetInstanceProcAddr(vkInstance, "vkCreateDebugUtilsMessengerEXT");

    if (!vkCreateDebugUtilsMessengerEXT) {
        Log("✗ VK_EXT_debug_utils NOT available" << endl);
        validationLayer_LegacyDetection_active = false;
        return;
    }

    VkDebugUtilsMessengerCreateInfoEXT createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT;
    createInfo.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_VERBOSE_BIT_EXT |
        VK_DEBUG_UTILS_MESSAGE_SEVERITY_INFO_BIT_EXT |
        VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT |
        VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
    createInfo.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT |
        VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
        VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
    createInfo.pfnUserCallback = debugCallback;
    createInfo.pUserData = nullptr;  // Could pass 'this' if needed

    if (vkCreateDebugUtilsMessengerEXT(vkInstance, &createInfo, nullptr, &debugMessenger) != VK_SUCCESS) {
        Log("ERROR: Failed to create debug messenger" << endl);
        validationLayer_LegacyDetection_active = false;
        return;
    }

    auto vkSubmitDebugUtilsMessageEXT = (PFN_vkSubmitDebugUtilsMessageEXT)
        vkGetInstanceProcAddr(vkInstance, "vkSubmitDebugUtilsMessageEXT");

    if (!vkSubmitDebugUtilsMessageEXT) {
        Log("ERROR: vkSubmitDebugUtilsMessageEXT not available" << endl);
        validationLayer_active = false;
        return;
    }

    // Step 2: Reset flag and trigger a validation event
    validationMessageReceived_General = false;

    // Trigger a validation message
    uint32_t deviceCount = 0;
    vkEnumeratePhysicalDevices(vkInstance, &deviceCount, nullptr);
    if (deviceCount > 0) {
        std::vector<VkPhysicalDevice> devices(deviceCount);
        vkEnumeratePhysicalDevices(vkInstance, &deviceCount, devices.data());

        // This legacy call triggers a validation warning
        VkPhysicalDeviceProperties props;
        Log("Validation Pre-Warning: Ignore this legacy warning\n");
        vkGetPhysicalDeviceProperties(devices[0], &props); // vkGetPhysicalDeviceProperties() will trigger warninig if 'Legacy Detection' is active

        //VkDebugUtilsMessengerCallbackDataEXT callbackData{};
        //callbackData.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CALLBACK_DATA_EXT;
        //callbackData.pMessage = "Validation layer detection test message";
        //callbackData.messageIdNumber = 0;
        //callbackData.pMessageIdName = "VALIDATION_TEST";

        //// Submit a test info message
        //vkSubmitDebugUtilsMessageEXT(
        //    vkInstance,
        //    VK_DEBUG_UTILS_MESSAGE_SEVERITY_INFO_BIT_EXT,
        //    VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT,
        //    &callbackData
        //);
    }

    // Step 3: Check if callback was triggered
    if (validationMessageReceived_General) {
        //Log("Validation layer IS ACTIVE (message received)" << endl);
        validationLayer_active = true;
    }
    else {
        //Log("Validation layer NOT active (no messages received)" << endl);
        validationLayer_active = false;
    }
    if (validationMessageReceived_LegacyDetection) {
        //Log("Validation layer IS ACTIVE (message received)" << endl);
        validationLayer_LegacyDetection_active = true;
    }
    else {
        //Log("Validation layer NOT active (no messages received)" << endl);
        validationLayer_LegacyDetection_active = false;
    }
    // Clean up messenger - we only needed it to detect if validation layers are active
    auto vkDestroyDebugUtilsMessengerEXT = (PFN_vkDestroyDebugUtilsMessengerEXT)
        vkGetInstanceProcAddr(vkInstance, "vkDestroyDebugUtilsMessengerEXT");
    if (vkDestroyDebugUtilsMessengerEXT) {
        vkDestroyDebugUtilsMessengerEXT(vkInstance, debugMessenger, nullptr);
        debugMessenger = VK_NULL_HANDLE;
    }
}
