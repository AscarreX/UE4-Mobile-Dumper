//
// Created by Ascarre on 03-12-2026.
//

#pragma once

#include <atomic>
#include "JavaNative.h"

enum class DumpTask {
    ScanOffsets,
    DumpLib,
    DumpStrings,
    DumpObjects,
    DumpSDK,
    DumpSDKW,
    DumpActors,
    DumpBones,
    DumpInternalSDK,
    DumpAll,
    ExportDownloads
};

inline std::mutex g_TaskMutex;
inline std::condition_variable g_TaskCv;
inline std::queue<DumpTask> g_TaskQueue;
inline std::atomic<bool> g_WorkerRunning{ false };

inline bool EnsureOffsetsReady() {
    if (Offsets::GNames != 0 && Offsets::GUObjectArray != 0) return true;
    DetectUnrealLibrary();
    if (Memory.ModuleBase == 0) {
        if (Offsets::LastError.empty()) Offsets::LastError = "Unreal library not loaded";
        return false;
    }

    Offsets::ResetDefaults();
    bool ok = OffsetFinder::FindAll();
    if (ok && EnsureDumpDirectory()) {
        DumpOffsets(Menu.DumpLocation);
    }
    return ok;
}

inline std::string OffsetFailureMessage() {
    if (!Offsets::LastError.empty()) return "Failed: " + Offsets::LastError;
    return "Failed to resolve offsets";
}

inline void DumperThread() {
    g_WorkerRunning.store(true);
    bool didInitialDetect = false;

    while (Menu.isRunning) {
        DumpTask task;
        bool hasTask = false;

        {
            std::unique_lock<std::mutex> lock(g_TaskMutex);
            if (!didInitialDetect && g_TaskQueue.empty()) {
                g_TaskCv.wait_for(lock, std::chrono::milliseconds(300), [] {
                    return !Menu.isRunning || !g_TaskQueue.empty();
                });
            } else {
                g_TaskCv.wait(lock, [] {
                    return !Menu.isRunning || !g_TaskQueue.empty();
                });
            }

            if (!Menu.isRunning) break;
            if (!g_TaskQueue.empty()) {
                task = g_TaskQueue.front();
                g_TaskQueue.pop();
                hasTask = true;
            }
        }

        if (!hasTask) {
            if (!didInitialDetect && DetectUnrealLibrary()) {
                didInitialDetect = true;
            }
            continue;
        }

        RefreshReadableMaps();

        if (!EnsureDumpDirectory()) {
            NotifyDumpStatus("Dump folder not writable", false);
            continue;
        }

        switch (task) {
            case DumpTask::ScanOffsets: {
                Offsets::ResetDefaults();
                if (DetectUnrealLibrary() && OffsetFinder::FindAll()) {
                    DumpOffsets(Menu.DumpLocation);
                    NotifyDumpStatus("Offsets resolved (" + Memory.TargetProcess + ")", true);
                } else {
                    NotifyDumpStatus(OffsetFailureMessage(), false);
                }
                break;
            }
            case DumpTask::DumpLib: {
                if (DetectUnrealLibrary()) {
                    DumpLib(Menu.DumpLocation);
                    std::string outPath = Menu.DumpLocation + "/" + Memory.TargetProcess;
                    std::error_code ec;
                    if (fs::exists(outPath, ec) && fs::file_size(outPath, ec) > 0) {
                        NotifyDumpStatus("Dumped " + Memory.TargetProcess, true);
                    } else {
                        NotifyDumpStatus("Failed writing " + Memory.TargetProcess, false);
                    }
                } else {
                    NotifyDumpStatus(OffsetFailureMessage(), false);
                }
                break;
            }
            case DumpTask::DumpStrings: {
                if (EnsureOffsetsReady()) {
                    int n = DumpStrings(Menu.DumpLocation);
                    NotifyDumpStatus("Dumped " + std::to_string(n) + " Strings", true);
                } else {
                    NotifyDumpStatus(OffsetFailureMessage(), false);
                }
                break;
            }
            case DumpTask::DumpObjects: {
                if (EnsureOffsetsReady()) {
                    int n = DumpObjects(Menu.DumpLocation);
                    NotifyDumpStatus("Dumped " + std::to_string(n) + " Objects", true);
                } else {
                    NotifyDumpStatus(OffsetFailureMessage(), false);
                }
                break;
            }
            case DumpTask::DumpSDK: {
                if (EnsureOffsetsReady()) {
                    DumpSDK(Menu.DumpLocation);
                    NotifyDumpStatus("Dumped SDK.txt", true);
                } else {
                    NotifyDumpStatus(OffsetFailureMessage(), false);
                }
                break;
            }
            case DumpTask::DumpSDKW: {
                if (EnsureOffsetsReady()) {
                    DumpSDKW(Menu.DumpLocation);
                    NotifyDumpStatus("Dumped SDKW.txt", true);
                } else {
                    NotifyDumpStatus(OffsetFailureMessage(), false);
                }
                break;
            }
            case DumpTask::DumpActors: {
                if (EnsureOffsetsReady()) {
                    int n = DumpActors(Menu.DumpLocation);
                    NotifyDumpStatus("Dumped " + std::to_string(n) + " Actors", true);
                } else {
                    NotifyDumpStatus(OffsetFailureMessage(), false);
                }
                break;
            }
            case DumpTask::DumpBones: {
                if (EnsureOffsetsReady()) {
                    int n = DumpBones(Menu.DumpLocation);
                    NotifyDumpStatus("Dumped " + std::to_string(n) + " Bones", true);
                } else {
                    NotifyDumpStatus(OffsetFailureMessage(), false);
                }
                break;
            }
            case DumpTask::DumpInternalSDK: {
                if (EnsureOffsetsReady()) {
                    size_t pkgs = 0, structs = 0, enums = 0;
                    if (DumpInternalSDK(Menu.DumpLocation, &pkgs, &structs, &enums)) {
                        NotifyDumpStatus("Dumped Internal C++ SDK (" + std::to_string(pkgs) + " pkgs, " + std::to_string(structs) + " classes)", true);
                    } else {
                        NotifyDumpStatus("Internal SDK dump failed", false);
                    }
                } else {
                    NotifyDumpStatus(OffsetFailureMessage(), false);
                }
                break;
            }
            case DumpTask::DumpAll: {
                if (EnsureOffsetsReady()) {
                    DumpAll(Menu.DumpLocation);
                    NotifyDumpStatus("Dumped All", true);
                } else {
                    NotifyDumpStatus(OffsetFailureMessage(), false);
                }
                break;
            }
            case DumpTask::ExportDownloads: {
                NotifyDumpStatus("", true);
                break;
            }
        }
    }

    g_WorkerRunning.store(false);
}

inline void EnsureWorkerRunning() {
    Menu.isRunning = true;
    bool expected = false;
    if (g_WorkerRunning.compare_exchange_strong(expected, true)) {
        std::thread(DumperThread).detach();
    }
}

inline void EnqueueDumpTask(DumpTask task) {
    EnsureWorkerRunning();
    {
        std::lock_guard<std::mutex> lock(g_TaskMutex);
        g_TaskQueue.push(task);
    }
    g_TaskCv.notify_one();
}
