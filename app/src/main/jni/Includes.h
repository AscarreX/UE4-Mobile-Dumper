//
// Created by Ascarre on 03-12-2026.
//

#pragma once

#include <jni.h>
#include <algorithm>
#include <cctype>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstring>
#include <dirent.h>
#include <dlfcn.h>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iomanip>
#include <iostream>
#include <list>
#include <map>
#include <mutex>
#include <queue>
#include <sstream>
#include <string>
#include <sys/uio.h>
#include <thread>
#include <unistd.h>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#ifndef __cpp_lib_filesystem
namespace std { namespace filesystem = __fs::filesystem; }
#endif

namespace fs = std::filesystem;

struct MemoryRequirements {
    std::string GameName = "UnrealGame";
    std::string TargetProcess;
    uintptr_t ModuleBase = 0;
    uintptr_t ModuleEnd = 0;
    size_t ModuleSize = 0;
} Memory;

struct MenuRequirements {
    bool isRunning = false;
    std::string BaseDumpDir;
    std::string DumpLocation;
    const char* MenuName = "UE Mobile Dumper";
    const char* Credits = "Ascarre";
} Menu;

inline JavaVM* g_JavaVM = nullptr;
inline jobject g_AppContext = nullptr;
